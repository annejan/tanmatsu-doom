// SPDX-FileCopyrightText: 2005-2014 Simon Howard
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Sound effects and the audio output for Crispy Doom, Heretic and Hexen on the
// Tanmatsu. Crispy's i_sound.c stays as it is and picks the modules:
//
// - Sound effects: the module below, the behaviour of crispy's i_sdlsound.c
//   (DMX and WAV lumps, sep/vol panning as Mix_SetPanning, crispy's pitch
//   shift, up to 32 channels) with its own mixer. i_sound.c, built without
//   SDL_mixer, lists only sound_pcsound_module, so the module has that name;
//   it plays the digital effects of the Sound Blaster family.
// - Music: crispy's own i_oplmusic.c (GENMIDI from the WAD, the DMX OPL
//   voice rules) on crispy's opl/ library, with the port's OPL driver
//   (opl_tanmatsu.c) and the DOSBox OPL3 emulator (components/dbopl).
//
// Both are made on the audio task of tanmatsu-port-kit (core 1): tpk_audio
// pulls 512 stereo frames at 44100 Hz from audio_fill(), which renders the OPL
// chip (and runs the song's timer queue) and mixes the effects into it. The
// game (core 0) only changes the channel table, under `sfx_lock`.
//
// Volume: the game scales each effect's `vol` by its sfx volume before it gets
// here; i_oplmusic.c turns the music volume into the OPL voices' levels.

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "deh_str.h"
#include "doomtype.h"
#include "i_sound.h"
#include "m_misc.h"
#include "opl_tanmatsu.h"
#include "w_wad.h"
#include "z_zone.h"

#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tpk_audio.h"

static char const TAG[] = "sound";

#define OUT_RATE     TPK_AUDIO_SAMPLE_RATE
#define BLOCK_FRAMES CONFIG_TPK_AUDIO_BLOCK_FRAMES
#define NUM_CHANNELS 32  // [crispy] up to 32 sound channels, as i_sdlsound.c

// Left over from the files that are not built: the configuration file keeps
// these.
char* music_pack_path     = "";
char* timidity_cfg_path   = "";
int   use_libsamplerate   = 0;
float libsamplerate_scale = 1.0f;

void I_InitTimidityConfig(void) {}

// ---------------------------------------------------------------- effects

// A sound effect, converted once to signed mono at its own rate, in PSRAM:
// 8-bit sources stay 8 bits (Hexen's 218 sounds are 3.2 M samples: 6.4 MB as
// 16-bit, which left too little for its levels), 16-bit ones stay 16.
// Never freed: a channel the mixer holds may still point at it. Strife's voices
// are the exception (below).
typedef struct {
    union {
        int8_t*  pcm8;
        int16_t* pcm16;
    };
    uint32_t len;   // samples
    uint32_t rate;  // Hz
    uint8_t  bits;  // 8 or 16
} sfx_data_t;

typedef struct {
    const sfx_data_t* sfx;   // NULL: free
    uint32_t          pos;   // sample
    uint32_t          frac;  // 1/65536 of a sample
    uint32_t          step;  // 16.16 samples per output frame
    int32_t           left, right;  // 0-255, as Mix_SetPanning
    uint32_t          serial;       // changes when the game restarts the channel
} channel_t;

static portMUX_TYPE sfx_lock = portMUX_INITIALIZER_UNLOCKED;
static channel_t    channels[NUM_CHANNELS];  // under sfx_lock
static uint32_t     next_serial;
static boolean      use_sfx_prefix;
static boolean      sfx_ready;

static void GetSfxLumpName(sfxinfo_t* sfx, char* buf, size_t buf_len) {
    // Linked sfx lumps? Get the lump number for the sound linked to.
    if (sfx->link != NULL) {
        sfx = sfx->link;
    }
    // Doom adds a DS* prefix to sound lumps; Heretic and Hexen don't do this.
    if (use_sfx_prefix) {
        M_snprintf(buf, buf_len, "ds%s", DEH_String(sfx->name));
    } else {
        M_StringCopy(buf, DEH_String(sfx->name), buf_len);
    }
}

// The lump to 16-bit samples: the formats of i_sdlsound.c, CacheSFX().
static sfx_data_t* ConvertSfx(int lumpnum) {
    const byte*        data    = W_CacheLumpNum(lumpnum, PU_STATIC);
    const unsigned int lumplen = W_LumpLength(lumpnum);
    unsigned int       samplerate, bits, length;
    const byte*        samples;

    if (lumplen > 44 && memcmp(data, "RIFF", 4) == 0 && memcmp(data + 8, "WAVEfmt ", 8) == 0) {
        // [crispy] WAV: PCM, mono, 8 or 16 bit.
        const unsigned fmtlen   = data[16] | (data[17] << 8) | (data[18] << 16) | (data[19] << 24);
        const unsigned format   = data[20] | (data[21] << 8);
        const unsigned channels = data[22] | (data[23] << 8);
        samplerate              = data[24] | (data[25] << 8) | (data[26] << 16) | (data[27] << 24);
        bits                    = data[34] | (data[35] << 8);
        length                  = data[40] | (data[41] << 8) | (data[42] << 16) | (data[43] << 24);
        if (fmtlen != 16 || format != 1 || channels != 1 || (bits != 8 && bits != 16)) {
            W_ReleaseLumpNum(lumpnum);
            return NULL;
        }
        if (length > lumplen - 44) {
            length = lumplen - 44;
        }
        samples = data + 44;
    } else if (lumplen >= 8 && data[0] == 0x03 && data[1] == 0x00) {
        // DMX: format 3, rate, length; 16 bytes of padding before and after
        // the samples, which DMX does not play.
        samplerate = (data[3] << 8) | data[2];
        length     = (data[7] << 24) | (data[6] << 16) | (data[5] << 8) | data[4];
        if (length > lumplen - 8 || length <= 48) {
            W_ReleaseLumpNum(lumpnum);
            return NULL;
        }
        bits    = 8;
        samples = data + 8 + 16;
        length -= 32;
    } else {
        W_ReleaseLumpNum(lumpnum);
        return NULL;
    }

    const uint32_t count = length / (bits / 8);
    sfx_data_t*    sfx   = heap_caps_malloc(sizeof(*sfx) + count * (bits / 8), MALLOC_CAP_SPIRAM);
    if (sfx == NULL || samplerate == 0 || count == 0) {
        free(sfx);
        W_ReleaseLumpNum(lumpnum);
        return NULL;
    }
    sfx->len  = count;
    sfx->rate = samplerate;
    sfx->bits = (uint8_t)bits;
    if (bits == 16) {
        sfx->pcm16 = (int16_t*)(sfx + 1);
        for (uint32_t i = 0; i < count; i++) {
            sfx->pcm16[i] = (int16_t)(samples[i * 2] | (samples[i * 2 + 1] << 8));
        }
    } else {
        sfx->pcm8 = (int8_t*)(sfx + 1);
        for (uint32_t i = 0; i < count; i++) {
            sfx->pcm8[i] = (int8_t)(samples[i] ^ 0x80);  // unsigned to signed
        }
    }
    W_ReleaseLumpNum(lumpnum);
    return sfx;
}

// driver_data for a sound that could not be converted: tried once, not on
// every play.
static char sfx_failed;

static sfx_data_t* CacheSfx(sfxinfo_t* sfxinfo) {
    if (sfxinfo->driver_data == NULL && sfxinfo->lumpnum >= 0) {
        sfx_data_t* sfx      = ConvertSfx(sfxinfo->lumpnum);
        sfxinfo->driver_data = sfx != NULL ? (void*)sfx : (void*)&sfx_failed;
    }
    if (sfxinfo->driver_data == &sfx_failed) {
        return NULL;
    }
    return sfxinfo->driver_data;
}

#ifdef CRISPY_GAME_STRIFE
// Strife's voices: 371 lumps in voices.wad, 27 MB, up to 309 KB each. Only one
// plays at a time (I_StartVoice() stops the one before), so only one is kept.
static sfxinfo_t*    voice_info;
static sfx_data_t*   voice_data;
static volatile bool mixing;     // under sfx_lock: MixSfx() has a copy of the table
static uint32_t      mix_round;  // under sfx_lock

// S_getVoice() gives a voice, and nothing else, this priority (strife/s_sound.c).
static boolean IsVoice(const sfxinfo_t* sfx) {
    return sfx->priority == INT_MIN;
}

static boolean VoicePlays(void) {
    boolean plays = false;
    taskENTER_CRITICAL(&sfx_lock);
    for (int i = 0; i < NUM_CHANNELS; i++) {
        plays = plays || (voice_data != NULL && channels[i].sfx == voice_data);
    }
    taskEXIT_CRITICAL(&sfx_lock);
    return plays;
}

static void DropVoice(void) {
    if (voice_data == NULL) {
        return;
    }
    taskENTER_CRITICAL(&sfx_lock);
    for (int i = 0; i < NUM_CHANNELS; i++) {
        if (channels[i].sfx == voice_data) {
            channels[i].sfx    = NULL;
            channels[i].serial = ++next_serial;
        }
    }
    // The mixer may be in the middle of a block with the voice in its copy.
    const uint32_t round = mix_round;
    bool           wait  = mixing;
    taskEXIT_CRITICAL(&sfx_lock);
    while (wait) {
        vTaskDelay(1);
        taskENTER_CRITICAL(&sfx_lock);
        wait = mixing && mix_round == round;
        taskEXIT_CRITICAL(&sfx_lock);
    }
    heap_caps_free(voice_data);
    voice_data              = NULL;
    voice_info->driver_data = NULL;
    voice_info              = NULL;
}
#endif

static void Tanmatsu_PrecacheSounds(sfxinfo_t* sounds, int num_sounds) {
    char    namebuf[9];
    int64_t t0 = esp_timer_get_time();
    for (int i = 0; i < num_sounds; ++i) {
        GetSfxLumpName(&sounds[i], namebuf, sizeof(namebuf));
        sounds[i].lumpnum = W_CheckNumForName(namebuf);
        if (sounds[i].lumpnum != -1) {
            CacheSfx(&sounds[i]);
        }
    }
    ESP_LOGI(TAG, "%d sound effects cached in %lld ms; PSRAM %u free", num_sounds,
             (esp_timer_get_time() - t0) / 1000, (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

static int Tanmatsu_GetSfxLumpNum(sfxinfo_t* sfx) {
    char namebuf[9];
    GetSfxLumpName(sfx, namebuf, sizeof(namebuf));
    return W_CheckNumForName(namebuf);
}

static void Panning(int vol, int sep, int32_t* left, int32_t* right) {
    int l = ((254 - sep) * vol) / 127;
    int r = ((sep)*vol) / 127;
    *left  = l < 0 ? 0 : l > 255 ? 255 : l;
    *right = r < 0 ? 0 : r > 255 ? 255 : r;
}

static void Tanmatsu_UpdateSoundParams(int handle, int vol, int sep) {
    if (!sfx_ready || handle < 0 || handle >= NUM_CHANNELS) {
        return;
    }
    int32_t left, right;
    Panning(vol, sep, &left, &right);
    taskENTER_CRITICAL(&sfx_lock);
    channels[handle].left  = left;
    channels[handle].right = right;
    taskEXIT_CRITICAL(&sfx_lock);
}

static int Tanmatsu_StartSound(sfxinfo_t* sfxinfo, int channel, int vol, int sep, int pitch) {
    if (!sfx_ready || channel < 0 || channel >= NUM_CHANNELS) {
        return -1;
    }
#ifdef CRISPY_GAME_STRIFE
    if (IsVoice(sfxinfo) && sfxinfo != voice_info) {
        DropVoice();
    }
#endif
    const sfx_data_t* sfx = CacheSfx(sfxinfo);
    if (sfx == NULL) {
        return -1;
    }
#ifdef CRISPY_GAME_STRIFE
    if (IsVoice(sfxinfo)) {
        voice_info = sfxinfo;
        voice_data = sfxinfo->driver_data;
    }
#endif
    // i_sdlsound.c resamples to (2 - pitch / 127) times the length; the same
    // as a step 127 / (254 - pitch) times as large.
    uint64_t step = ((uint64_t)sfx->rate << 16) / OUT_RATE;
    if (snd_pitchshift && pitch != NORM_PITCH) {
        const int den = 254 - pitch < 32 ? 32 : 254 - pitch;
        step          = step * NORM_PITCH / den;
    }
    int32_t left, right;
    Panning(vol, sep, &left, &right);

    taskENTER_CRITICAL(&sfx_lock);
    channel_t* c = &channels[channel];
    c->sfx       = sfx;
    c->pos       = 0;
    c->frac      = 0;
    c->step      = (uint32_t)step;
    c->left      = left;
    c->right     = right;
    c->serial    = ++next_serial;
    taskEXIT_CRITICAL(&sfx_lock);
    return channel;
}

static void Tanmatsu_StopSound(int handle) {
    if (!sfx_ready || handle < 0 || handle >= NUM_CHANNELS) {
        return;
    }
    taskENTER_CRITICAL(&sfx_lock);
    channels[handle].sfx    = NULL;
    channels[handle].serial = ++next_serial;
    taskEXIT_CRITICAL(&sfx_lock);
}

static boolean Tanmatsu_SoundIsPlaying(int handle) {
    if (!sfx_ready || handle < 0 || handle >= NUM_CHANNELS) {
        return false;
    }
    return channels[handle].sfx != NULL;
}

static void Tanmatsu_UpdateSound(void) {
    // The mixer frees a channel at the end of its sound.
#ifdef CRISPY_GAME_STRIFE
    if (voice_data != NULL && !VoicePlays()) {
        DropVoice();
    }
#endif
}

static boolean Tanmatsu_InitSound(GameMission_t mission) {
    use_sfx_prefix = (mission == doom || mission == strife);
    memset(channels, 0, sizeof(channels));
    sfx_ready = true;
    ESP_LOGI(TAG, "Sound effects: %d channels at %d Hz", NUM_CHANNELS, OUT_RATE);
    return true;
}

static void Tanmatsu_ShutdownSound(void) {
    taskENTER_CRITICAL(&sfx_lock);
    for (int i = 0; i < NUM_CHANNELS; i++) {
        channels[i].sfx = NULL;
    }
    taskEXIT_CRITICAL(&sfx_lock);
    sfx_ready = false;
}

static const snddevice_t sound_tanmatsu_devices[] = {
    SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER, SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32,
};

const sound_module_t sound_pcsound_module = {
    sound_tanmatsu_devices,
    arrlen(sound_tanmatsu_devices),
    Tanmatsu_InitSound,
    Tanmatsu_ShutdownSound,
    Tanmatsu_GetSfxLumpNum,
    Tanmatsu_UpdateSound,
    Tanmatsu_UpdateSoundParams,
    Tanmatsu_StartSound,
    Tanmatsu_StopSound,
    Tanmatsu_SoundIsPlaying,
    Tanmatsu_PrecacheSounds,
};

// No music packs (no Ogg or FLAC decoder): I_RegisterSong() goes on to OPL.
static boolean no_music(void) {
    return false;
}
const music_module_t music_pack_module = {
    .sound_devices     = NULL,
    .num_sound_devices = 0,
    .Init              = no_music,
};

// ---------------------------------------------------------------- the mixer

// The audio task's buffers, in internal RAM (linker.lf keeps this file's .bss
// there).
static int32_t mix[BLOCK_FRAMES * 2];
static int16_t music[BLOCK_FRAMES * 2];
static channel_t playing[NUM_CHANNELS];

static struct {
    uint32_t blocks, frames, gaps, slow, busiest;
    int64_t  music_us, music_max, sfx_us, last_call, since;
} stats;

// Mixes the effects into mix[]. Copies the channel table under the lock, mixes
// without it, and writes back where each sound got to, unless the game
// restarted or stopped that channel in the meantime.
static IRAM_ATTR int MixSfx(int frames) {
    int busy = 0;
    taskENTER_CRITICAL(&sfx_lock);
    memcpy(playing, channels, sizeof(playing));
#ifdef CRISPY_GAME_STRIFE
    mixing = true;
    mix_round++;
#endif
    taskEXIT_CRITICAL(&sfx_lock);

    for (int c = 0; c < NUM_CHANNELS; c++) {
        channel_t* ch = &playing[c];
        if (ch->sfx == NULL) {
            continue;
        }
        busy++;
        const uint32_t len  = ch->sfx->len;
        uint32_t       pos  = ch->pos;
        uint32_t       frac = ch->frac;
        const int32_t  l = ch->left, r = ch->right;
        // Linear interpolation from the effect's rate (11025 Hz mostly).
        // 8-bit samples are scaled to 16 bits by 256, as (x << 8).
#define MIX_LOOP(PCM, SHIFT)                                                  \
    for (int i = 0; i < frames && pos < len; i++) {                           \
        const int32_t a = (int32_t)PCM[pos] << SHIFT;                         \
        const int32_t b = pos + 1 < len ? (int32_t)PCM[pos + 1] << SHIFT : 0; \
        const int32_t s = a + (((b - a) * (int32_t)(frac >> 1)) >> 15);      \
        mix[i * 2] += (s * l) >> 8;                                           \
        mix[i * 2 + 1] += (s * r) >> 8;                                       \
        frac += ch->step;                                                     \
        pos += frac >> 16;                                                    \
        frac &= 0xffff;                                                       \
    }
        if (ch->sfx->bits == 16) {
            const int16_t* pcm = ch->sfx->pcm16;
            MIX_LOOP(pcm, 0)
        } else {
            const int8_t* pcm = ch->sfx->pcm8;
            MIX_LOOP(pcm, 8)
        }
#undef MIX_LOOP
        ch->pos  = pos;
        ch->frac = frac;
        if (pos >= len) {
            ch->sfx = NULL;
        }
    }

    taskENTER_CRITICAL(&sfx_lock);
    for (int c = 0; c < NUM_CHANNELS; c++) {
        if (channels[c].sfx != NULL && channels[c].serial == playing[c].serial) {
            channels[c].pos  = playing[c].pos;
            channels[c].frac = playing[c].frac;
            channels[c].sfx  = playing[c].sfx;
        }
    }
#ifdef CRISPY_GAME_STRIFE
    mixing = false;
#endif
    taskEXIT_CRITICAL(&sfx_lock);
    return busy;
}

static void LogStats(int64_t now) {
    const float secs = (now - stats.since) / 1e6f;
    const float block_us = 1e6f * BLOCK_FRAMES / OUT_RATE;
    if (stats.blocks == 0) {
        return;
    }
    ESP_LOGI(TAG,
             "codec took %.0f Hz; music %lld us/block (max %lld) = %.1f%% of core 1, effects %lld us/block, "
             "up to %lu channels; %lu gaps, %lu slow blocks; stack %u free",
             stats.frames / secs, stats.music_us / stats.blocks, stats.music_max,
             100.0f * stats.music_us / stats.blocks / block_us, stats.sfx_us / stats.blocks,
             (unsigned long)stats.busiest, (unsigned long)stats.gaps, (unsigned long)stats.slow,
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    memset(&stats, 0, sizeof(stats));
    stats.since     = now;
    stats.last_call = now;
}

// tpk_audio's fill callback, on the audio task.
static IRAM_ATTR void audio_fill(int16_t* out, int frames) {
    const int64_t t0 = esp_timer_get_time();
    // A call much later than one block after the last: the codec's DMA queue
    // (about 33 ms) probably ran dry.
    const int64_t block_us = (int64_t)frames * 1000000 / OUT_RATE;
    if (stats.last_call != 0 && t0 - stats.last_call > block_us * 5 / 2) {
        stats.gaps++;
    }
    stats.last_call = t0;
    if (stats.since == 0) {
        stats.since = t0;
    }

    while (frames > 0) {
        const int     n  = frames > BLOCK_FRAMES ? BLOCK_FRAMES : frames;
        const int64_t tm = esp_timer_get_time();
        if (opl_tanmatsu_render(music, n)) {
            for (int i = 0; i < n * 2; i++) {
                mix[i] = music[i];
            }
        } else {
            memset(mix, 0, n * 2 * sizeof(mix[0]));
        }
        const int64_t t1 = esp_timer_get_time();
        const int     busy = MixSfx(n);
        const int64_t t2 = esp_timer_get_time();
        for (int i = 0; i < n * 2; i++) {
            const int32_t s = mix[i];
            out[i]          = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
        }
        stats.music_us += t1 - tm;
        if (t1 - tm > stats.music_max) {
            stats.music_max = t1 - tm;
        }
        stats.sfx_us += t2 - t1;
        if ((uint32_t)busy > stats.busiest) {
            stats.busiest = busy;
        }
        stats.frames += n;
        out += n * 2;
        frames -= n;
    }
    stats.blocks++;
    const int64_t now = esp_timer_get_time();
    if (now - t0 > block_us) {
        stats.slow++;
    }
    if (now - stats.since >= 10 * 1000000) {
        LogStats(now);
    }
}

// ---------------------------------------------------------------- start, stop

// From main.c, before the game starts: the OPL driver needs the audio task
// running when i_oplmusic.c starts it. `tmpdir` is where i_oplmusic.c writes
// each song as a MIDI file for a moment (M_TempFile()).
void crispy_sound_start(const char* tmpdir) {
    setenv("TMPDIR", tmpdir, 1);
    opl_tanmatsu_set_rate(OUT_RATE);
    if (tpk_audio_start(audio_fill) == ESP_OK) {
        opl_tanmatsu_set_ready(1);
        ESP_LOGI(TAG, "Audio out at %d Hz; music: %s at %u Hz", OUT_RATE, opl_tanmatsu_emulator(),
                 opl_tanmatsu_rate());
    } else {
        ESP_LOGE(TAG, "No audio output: the game runs silent");
    }
}

void crispy_sound_stop(void) {
    tpk_audio_stop();
}
