// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Doom shootout, candidate doomgeneric: the port kit's start-up (crash record,
// SD log, build stamp), then doomgeneric on its own task on core 0. The
// engine's stdout and stderr go to the SD log too, so a timedemo result
// ("timed N gametics in M realtics") lands in /sd/doom/log.txt.
//
// Arguments: /sd/doom/args.txt if it exists (one line, split on spaces),
// else "-iwad /sd/doom/doom1.wad".


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "bsp/storage.h"
#include "doomgeneric.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_sdlog.h"

static char const TAG[] = "doom-dg";

#define SD_ROOT  "/sd"
#define DATA_DIR SD_ROOT "/doom"

extern volatile uint32_t dg_frames;
extern volatile int64_t  dg_convert_us;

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

void dg_tanmatsu_leave(void) {
    tpk_crashlog_pause(true);
    fflush(stdout);
    fflush(stderr);
    ESP_LOGI(TAG, "Leaving");
    tpk_display_present_wait_ms(500);
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
}

// exit() from I_Quit and I_Error: to the launcher, not into a panic.
void __real_exit(int code);
void __wrap_exit(int code) {
    ESP_LOGI(TAG, "exit(%d)", code);
    dg_tanmatsu_leave();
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

static int   doom_argc;
static char* doom_argv[24];

static void read_args(void) {
    static char line[512];
    doom_argv[doom_argc++] = "doom";
    FILE* f                = fopen(DATA_DIR "/args.txt", "r");
    if (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        for (char* tok = strtok(line, " \t\r\n"); tok != NULL && doom_argc < 23; tok = strtok(NULL, " \t\r\n")) {
            doom_argv[doom_argc++] = tok;
        }
    } else {
        doom_argv[doom_argc++] = "-iwad";
        doom_argv[doom_argc++] = DATA_DIR "/doom1.wad";
    }
    if (f != NULL) {
        fclose(f);
    }
    doom_argv[doom_argc] = NULL;
    for (int i = 0; i < doom_argc; i++) {
        ESP_LOGI(TAG, "arg %d: %s", i, doom_argv[i]);
    }
}

static void heartbeat_task(void* arg) {
    uint32_t last_frames = 0, last_shown = 0;
    int64_t  last_us = esp_timer_get_time(), last_conv = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        const int64_t       now    = esp_timer_get_time();
        const uint32_t      frames = dg_frames;
        const int64_t       conv   = dg_convert_us;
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

static void doom_task(void* arg) {
    doomgeneric_Create(doom_argc, doom_argv);
    for (;;) {
        doomgeneric_Tick();
        tpk_crashlog_progress();
    }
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
    ESP_LOGI(TAG, "Doom shootout: doomgeneric %s, ELF %s", app->version, elf);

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
    tpk_crashlog_watch();
    redirect_stdio();
    read_args();

    xTaskCreatePinnedToCore(heartbeat_task, "beat", 4096, NULL, 2, NULL, 1);
    // The game's stack in PSRAM, its TCB internal (as TaDoom does).
    static StaticTask_t tcb;
    StackType_t*        stack = heap_caps_malloc(65536, MALLOC_CAP_SPIRAM);
    xTaskCreateStaticPinnedToCore(doom_task, "doom", 65536, NULL, 5, stack, &tcb, 0);
}
