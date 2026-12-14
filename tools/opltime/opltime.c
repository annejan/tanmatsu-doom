// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Measures the OPL music path of the port on the PC: crispy's i_oplmusic.c
// (GENMIDI from the WAD), crispy's opl/ library and the port's driver
// (components/crispy/port/opl_tanmatsu.c) with one emulator, rendering one
// song for N seconds. Prints the CPU time the render calls took, and can
// write the sound as a WAV file to listen to. build.sh builds one binary per
// emulator.
//
//   opltime-dosbox doom1.wad D_E1M1 60 22050 [-opl2] [out.wav]

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "doomtype.h"
#include "i_sound.h"
#include "opl_tanmatsu.h"

// ---------------------------------------------------------------- the WAD

static FILE* wad;
static struct {
    int32_t pos, size;
    char    name[8];
} dir[8192];
static int numlumps;

static void* lump(const char* name, int* len) {
    for (int i = numlumps - 1; i >= 0; i--) {
        if (strncasecmp(dir[i].name, name, 8) == 0) {
            void* p = malloc(dir[i].size);
            fseek(wad, dir[i].pos, SEEK_SET);
            if (fread(p, 1, dir[i].size, wad) != (size_t)dir[i].size) {
                exit(1);
            }
            if (len) *len = dir[i].size;
            return p;
        }
    }
    fprintf(stderr, "no lump %s\n", name);
    exit(1);
}

// ---------------------------------------------------------------- what the engine would give

int   snd_samplerate = 44100;
void* W_CacheLumpName(const char* name, int tag) {
    return lump(name, NULL);
}
void W_ReleaseLumpName(const char* name) {}
const char* DEH_String(const char* s) {
    return s;
}
void* Z_Malloc(int size, int tag, void* user) {
    return malloc(size);
}
void Z_Free(void* p) {
    free(p);
}
void* I_Realloc(void* p, size_t n) {
    return realloc(p, n);
}
boolean IsMid(byte* mem, int len) {
    return len > 4 && !memcmp(mem, "MThd", 4);
}
FILE* M_fopen(const char* f, const char* m) {
    return fopen(f, m);
}
int M_remove(const char* f) {
    return remove(f);
}
int M_snprintf(char* buf, size_t len, const char* s, ...) {
    va_list a;
    va_start(a, s);
    int r = vsnprintf(buf, len, s, a);
    va_end(a);
    return r;
}
boolean M_StringConcat(char* dest, const char* src, size_t n) {
    strncat(dest, src, n - strlen(dest) - 1);
    return true;
}
char* M_TempFile(const char* s) {
    const char* t   = getenv("TMPDIR");
    char*       out = malloc(512);
    snprintf(out, 512, "%s/%s", t ? t : "/tmp", s);
    return out;
}
boolean M_WriteFile(const char* name, const void* source, int length) {
    FILE* f = fopen(name, "wb");
    if (!f) return false;
    fwrite(source, 1, length, f);
    fclose(f);
    return true;
}

// ---------------------------------------------------------------- main

static void put32(FILE* f, uint32_t v) {
    fwrite(&v, 4, 1, f);
}
static void put16(FILE* f, uint16_t v) {
    fwrite(&v, 2, 1, f);
}

int main(int argc, char** argv) {
    if (argc < 5) {
        fprintf(stderr, "%s wad lump seconds rate [-opl2] [out.wav]\n", argv[0]);
        return 1;
    }
    const int   seconds = atoi(argv[3]);
    const int   rate    = atoi(argv[4]);
    const char* outname = NULL;
    for (int i = 5; i < argc; i++) {
        if (strcmp(argv[i], "-opl2") == 0) {
            snd_dmxoption = "";
        } else {
            outname = argv[i];
        }
    }
    wad = fopen(argv[1], "rb");
    char    id[4];
    int32_t n, off;
    if (!wad || fread(id, 4, 1, wad) != 1 || fread(&n, 4, 1, wad) != 1 || fread(&off, 4, 1, wad) != 1) {
        return 1;
    }
    numlumps = n;
    fseek(wad, off, SEEK_SET);
    if (fread(dir, 16, n, wad) != (size_t)n) {
        return 1;
    }

    opl_tanmatsu_set_rate(rate);
    opl_tanmatsu_set_ready(1);
    if (!music_opl_module.Init()) {
        return 1;
    }
    music_opl_module.SetMusicVolume(64);  // Doom's default: 8 of 15, times 8
    int   len;
    void* song   = lump(argv[2], &len);
    void* handle = music_opl_module.RegisterSong(song, len);
    music_opl_module.PlaySong(handle, true);

    const int frames = seconds * rate;
    int16_t*  out    = malloc(frames * 4);
    // Blocks of 256 frames: the badge's 512-frame block at half the rate.
    struct timespec t0, t1;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t0);
    for (int done = 0; done < frames; done += 256) {
        opl_tanmatsu_render(out + done * 2, frames - done < 256 ? frames - done : 256);
    }
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t1);
    const double ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;

    double sum = 0;
    int    peak = 0;
    for (int i = 0; i < frames * 2; i++) {
        sum += (double)out[i] * out[i];
        if (abs(out[i]) > peak) peak = abs(out[i]);
    }
    printf("%-28s %s %5d Hz %s: %d s of music in %.1f ms CPU (%.3f%% of one core), rms %.0f, peak %d\n",
           opl_tanmatsu_emulator(), argv[2], rate, strcmp(snd_dmxoption, "") ? "OPL3" : "OPL2", seconds, ms,
           ms / (seconds * 10.0), sqrt(sum / (frames * 2)), peak);

    if (outname) {
        FILE* f = fopen(outname, "wb");
        fwrite("RIFF", 4, 1, f);
        put32(f, 36 + frames * 4);
        fwrite("WAVEfmt ", 8, 1, f);
        put32(f, 16);
        put16(f, 1);
        put16(f, 2);
        put32(f, rate);
        put32(f, rate * 4);
        put16(f, 4);
        put16(f, 16);
        fwrite("data", 4, 1, f);
        put32(f, frames * 4);
        fwrite(out, 4, frames, f);
        fclose(f);
    }
    return 0;
}
