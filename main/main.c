// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Doom shootout, candidate Crispy Doom: the port kit's start-up (crash record,
// SD log, build stamp), then Crispy Doom on its own task on core 0. The
// engine's stdout and stderr go to the SD log too, so a timedemo result
// ("timed N gametics in M realtics") lands in /sd/doom/log.txt.
//
// Arguments: /sd/doom/args.txt (Heretic: args-heretic.txt, Hexen:
// args-hexen.txt) if it exists (one line, split on spaces), else the game
// picker (game_picker.c): the IWADs on the card, a list on the panel when
// there is more than one. Each game gets its own folder for configuration
// and saves (/sd/doom/doom2/ and so on), also from args.txt when it names
// the -iwad. Add -hires and -wide for 640x400 and widescreen (see
// components/crispy/port/i_video_tanmatsu.c).


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "bsp/storage.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "game_picker.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "nvs_flash.h"
#include "tpk_audio.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_sdlog.h"

static char const TAG[] = "crispy";

#define SD_ROOT  "/sd"
#define DATA_DIR SD_ROOT "/doom"

extern volatile uint32_t crispy_frames;
extern volatile int64_t  crispy_convert_us;
void crispy_main(int argc, char** argv);
extern const char* const crispy_tanmatsu_game;  // "doom", "heretic" or "hexen"
void I_TanmatsuStopInput(void);                 // i_input_tanmatsu.c: USB host
void I_TanmatsuRequestQuit(void);               // i_input_tanmatsu.c: quit on the next tic

// Sound (components/crispy/port/i_sound_tanmatsu.c): the audio task must run
// before the game starts its music.
void crispy_sound_start(const char* tmpdir);
void crispy_sound_stop(void);

static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        err = bsp_storage_mount(BSP_STORAGE_TYPE_SDCARD, SD_ROOT);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

static TaskHandle_t doom_handle;

// The volume keys' level (i_volume_tanmatsu.c), kept between runs in
// volume.txt; not when -volume set it for this run. -2: nothing to save
// (sound not started yet, or -volume given).
#define VOLUME_FILE DATA_DIR "/volume.txt"
static int volume_loaded = -2;

static void volume_load(void) {
    volume_loaded = tpk_audio_get_volume();
    FILE* f = fopen(VOLUME_FILE, "r");
    if (f == NULL) {
        return;
    }
    int v;
    if (fscanf(f, "%d", &v) == 1 && v >= 0 && v <= 100) {
        volume_loaded = v;
        tpk_audio_set_volume(v);
        ESP_LOGI(TAG, "Volume %d (volume.txt)", v);
    }
    fclose(f);
}

static void volume_save(void) {
    const int v = tpk_audio_get_volume();
    if (volume_loaded == -2 || v == volume_loaded) {
        return;
    }
    FILE* f = fopen(VOLUME_FILE, "w");
    if (f != NULL) {
        fprintf(f, "%d\n", v);
        fclose(f);
    }
}

// The way back to the launcher, once: a second caller (the power button
// pressed again while exit() runs) waits here for the restart.
void crispy_tanmatsu_leave(void) {
    static volatile int leaving;
    if (__atomic_exchange_n(&leaving, 1, __ATOMIC_SEQ_CST)) {
        for (;;) {
            vTaskDelay(portMAX_DELAY);
        }
    }
    tpk_crashlog_pause(true);
    fflush(stdout);
    fflush(stderr);
    ESP_LOGI(TAG, "Leaving");
    volume_save();
    crispy_sound_stop();
    I_TanmatsuStopInput();
    tpk_display_present_wait_ms(500);
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
}

// exit() from I_Quit and I_Error: to the launcher, not into a panic.
void __real_exit(int code);
void __wrap_exit(int code) {
    ESP_LOGI(TAG, "exit(%d)", code);
    crispy_tanmatsu_leave();
    __real_exit(code);
}

// stdout and stderr of the engine: to the console and the SD log.
static ssize_t log_write(void* cookie, const char* buf, size_t size) {
    tpk_sdlog_printf("%.*s", (int)size, buf);
    return (ssize_t)size;
}

static void redirect_stdio(void) {
    cookie_io_functions_t io = {.write = log_write};
    FILE*                 f  = fopencookie(NULL, "w", io);
    if (f != NULL) {
        setvbuf(f, NULL, _IOLBF, 256);
        stdout = f;
        stderr = f;
    }
}

#define MAX_ARGS 40
static int   doom_argc;
static char* doom_argv[MAX_ARGS];

static bool has_arg(const char* name) {
    for (int i = 1; i < doom_argc; i++) {
        if (strcasecmp(doom_argv[i], name) == 0) {
            return true;
        }
    }
    return false;
}

static void add_arg(char* arg) {
    if (doom_argc < MAX_ARGS - 1) {
        doom_argv[doom_argc++] = arg;
    }
}

// The game's own folder for its configuration and saves, unless the
// arguments name them already.
static void add_game_folder(game_choice_t* choice) {
    mkdir(choice->folder, 0777);
    if (!has_arg("-savedir")) {
        add_arg("-savedir");
        add_arg(choice->folder);
    }
    if (!has_arg("-config")) {
        add_arg("-config");
        add_arg(choice->config);
    }
    if (!has_arg("-extraconfig")) {
        add_arg("-extraconfig");
        add_arg(choice->extraconfig);
    }
}

// False: no game to start (the picker said so on the panel), or the player
// left the picker.
static bool read_args(void) {
    static char          line[512];
    static game_choice_t choice;
    doom_argv[doom_argc++] = DATA_DIR "/crispy";
    // Doom reads args.txt; Heretic and Hexen read args-heretic.txt and
    // args-hexen.txt, so the three apps can share the folder.
    static char args_path[64];
    const bool  is_doom = strcmp(crispy_tanmatsu_game, "doom") == 0;
    snprintf(args_path, sizeof(args_path), is_doom ? DATA_DIR "/args.txt" : DATA_DIR "/args-%s.txt",
             crispy_tanmatsu_game);
    FILE* f = fopen(args_path, "r");
    if (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        ESP_LOGI(TAG, "Game %s, arguments from %s (no picker)", crispy_tanmatsu_game, args_path);
        for (char* tok = strtok(line, " \t\r\n"); tok != NULL && doom_argc < MAX_ARGS - 10;
             tok = strtok(NULL, " \t\r\n")) {
            doom_argv[doom_argc++] = tok;
        }
        const char* iwad = NULL;
        for (int i = 1; i + 1 < doom_argc; i++) {
            if (strcasecmp(doom_argv[i], "-iwad") == 0) {
                iwad = doom_argv[i + 1];
            }
        }
        if (iwad != NULL && game_picker_folder_for_iwad(crispy_tanmatsu_game, iwad, &choice)) {
            add_game_folder(&choice);
        } else if (!has_arg("-savedir")) {
            // Crispy's own save folder is "" here (its configuration folder
            // is the program's folder), and the card has no current folder.
            add_arg("-savedir");
            add_arg(DATA_DIR);
        }
        fclose(f);
    } else {
        if (f != NULL) {
            fclose(f);
        }
        if (!game_picker_choose(crispy_tanmatsu_game, &choice)) {
            return false;
        }
        ESP_LOGI(TAG, "Game %s: %s, %s%s%s%s%s", crispy_tanmatsu_game, choice.title, choice.iwad,
                 choice.file[0] ? " + " : "", choice.file, choice.addons[0] ? ", crispy adds " : "",
                 choice.addons);
        add_arg("-iwad");
        add_arg(choice.iwad);
        if (choice.file[0] != '\0') {
            add_arg("-file");
            add_arg(choice.file);
        }
        add_game_folder(&choice);
    }
    // Crispy's zone asks for 32 MiB and halves nothing: it tries one MiB less
    // until malloc gives it. That takes nearly all PSRAM, and a second zone
    // (twice as big) can never come. A fixed 16 MiB leaves room for the rest.
    if (!has_arg("-mb")) {
        add_arg("-mb");
        add_arg("16");
    }
    doom_argv[doom_argc] = NULL;
    for (int i = 0; i < doom_argc; i++) {
        ESP_LOGI(TAG, "arg %d: %s", i, doom_argv[i]);
    }
    tpk_sdlog_flush();
    return true;
}

static void heartbeat_task(void* arg) {
    uint32_t last_frames = 0, last_shown = 0;
    int64_t  last_us = esp_timer_get_time(), last_conv = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        const int64_t       now    = esp_timer_get_time();
        const uint32_t      frames = crispy_frames;
        const int64_t       conv   = crispy_convert_us;
        tpk_display_stats_t shown;
        tpk_display_get_stats(&shown);
        const float secs = (now - last_us) / 1e6f;
        const uint32_t n = frames - last_frames;
        ESP_LOGI(TAG, "%.1f frames/s made, %.1f shown, convert %lld us/frame; internal %u free, PSRAM %u free",
                 n / secs, (shown.presented - last_shown) / secs, n ? (conv - last_conv) / n : 0LL,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        last_frames = frames;
        last_shown  = shown.presented;
        last_conv   = conv;
        last_us     = now;
    }
}

// Switches for runs with nobody at the badge, from args.txt:
//   -quitafter N  leave to the launcher after N seconds
//   -volume N     hardware volume 0-100 (15 at night)
static int arg_value(const char* name, int fallback) {
    for (int i = 1; i + 1 < doom_argc; i++) {
        if (strcmp(doom_argv[i], name) == 0) {
            return atoi(doom_argv[i + 1]);
        }
    }
    return fallback;
}

// From a task that is not the game's: stop the game where it is, so the
// teardown does not pull the input, sound and log from under it.
void crispy_tanmatsu_leave_now(void) {
    if (doom_handle != NULL && xTaskGetCurrentTaskHandle() != doom_handle) {
        vTaskSuspend(doom_handle);
    }
    crispy_tanmatsu_leave();
}

static void quit_timer_task(void* arg) {
    const int seconds = (int)(intptr_t)arg;
    vTaskDelay(pdMS_TO_TICKS(seconds * 1000));
    ESP_LOGI(TAG, "-quitafter %d: time is up", seconds);
    // As the power button: the game quits on its next tic and saves its
    // configuration. If it does not within 5 s, stop it here.
    I_TanmatsuRequestQuit();
    vTaskDelay(pdMS_TO_TICKS(5000));
    ESP_LOGW(TAG, "-quitafter: the game did not quit, leaving now");
    crispy_tanmatsu_leave_now();
}

static void doom_task(void* arg) {
    // D_DoomMain() does not return; I_StartTic feeds the stall detector.
    crispy_main(doom_argc, doom_argv);
    crispy_tanmatsu_leave();
}

void app_main(void) {
    const bool crashed = tpk_crashlog_pending();

    esp_err_t res = nvs_flash_init();
    if (res == ESP_ERR_NVS_NO_FREE_PAGES || res == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,
            },
    };
    if (bsp_device_initialize(&bsp_configuration) != ESP_OK) {
        ESP_LOGE(TAG, "BSP init failed");
        return;
    }

    const bool have_card = mount_sd_card() == ESP_OK;
    if (have_card) {
        mkdir(DATA_DIR, 0777);
        tpk_sdlog_start(DATA_DIR "/log.txt", DATA_DIR "/log.old.txt");
    }
    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "Doom shootout: Crispy Doom %s, ELF %s", app->version, elf);

    tpk_crashlog_report();
    tpk_crashlog_report_stall();
    tpk_sdlog_flush();
    if (crashed) {
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }
    if (!have_card) {
        ESP_LOGE(TAG, "No SD card");
        bsp_device_restart_to_launcher();
        return;
    }
    redirect_stdio();
    // The picker waits for a key as long as it takes: the stall watch starts
    // after it.
    if (!read_args()) {
        crispy_tanmatsu_leave();
        return;
    }
    tpk_crashlog_watch();

    crispy_sound_start(DATA_DIR);
    const int volume = arg_value("-volume", -1);
    if (volume >= 0) {
        tpk_audio_set_volume(volume);
        volume_loaded = -2;  // for this run only: not saved
        ESP_LOGI(TAG, "Volume %d", volume);
    } else {
        volume_load();
    }
    const int quit_after = arg_value("-quitafter", 0);
    if (quit_after > 0) {
        xTaskCreatePinnedToCore(quit_timer_task, "quitafter", 3072, (void*)(intptr_t)quit_after, 3, NULL, 1);
    }
    xTaskCreatePinnedToCore(heartbeat_task, "beat", 4096, NULL, 2, NULL, 1);
    // The game's stack in internal RAM if it fits, else in PSRAM.
    if (xTaskCreatePinnedToCore(doom_task, "doom", 65536, NULL, 5, &doom_handle, 0) != pdPASS) {
        ESP_LOGW(TAG, "No internal RAM for the game stack: it goes to PSRAM");
        xTaskCreatePinnedToCoreWithCaps(doom_task, "doom", 65536, NULL, 5, &doom_handle, 0, MALLOC_CAP_SPIRAM);
    }
}
