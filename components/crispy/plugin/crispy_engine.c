// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The app's side of the engine plugins (crispy_engine.h): the engine area,
// and loading doom.plg, heretic.plg, hexen.plg or strife.plg into it. Only one engine is
// in memory: the area is as big as the biggest (code, data and .bss). From
// tanmatsu-scummvm (components/scummvm/port/tanmatsu_plugins.cpp).
//
// Call from a task with its stack in internal RAM (app_main): SD card reads
// from a task with a PSRAM stack crashed in ScummVM.

#include "crispy_engine.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_cache.h"
#include "esp_log.h"

static char const TAG[] = "engine";

#ifndef CRISPY_ENGINE_AREA_KB
#define CRISPY_ENGINE_AREA_KB 3584
#endif

EXT_RAM_BSS_ATTR __attribute__((aligned(128))) uint8_t crispy_engine_area[CRISPY_ENGINE_AREA_KB * 1024];

// Where the plugins are: next to the app when it comes from the app
// repository, else in the game folder (make install-engines).
static const char* const engine_dirs[] = {
    "/sd/apps/com.annejan.doom",
    "/int/apps/com.annejan.doom",
    "/sd/doom/engines",
};

static const crispy_engine_head_t* loaded;

// errno for the engines (port/errno_tanmatsu.h): the calling task's.
int* crispy_errno(void) {
    return &errno;
}

static const char* app_sha256(void) {
    static char sha[65];
    if (sha[0] == '\0') {
        const uint8_t* raw = esp_app_get_description()->app_elf_sha256;
        for (int i = 0; i < 32; i++) {
            snprintf(sha + 2 * i, 3, "%02x", raw[i]);
        }
    }
    return sha;
}

static bool read_head(FILE* f, const char* path, crispy_engine_head_t* head) {
    if (fread(head, 1, sizeof(*head), f) != sizeof(*head) || head->magic != CRISPY_ENGINE_MAGIC) {
        ESP_LOGW(TAG, "%s: not an engine plugin", path);
        return false;
    }
    if (head->head_version != CRISPY_ENGINE_HEAD_VERSION) {
        ESP_LOGW(TAG, "%s: plugin format %u, this app reads %u", path, (unsigned)head->head_version,
                 CRISPY_ENGINE_HEAD_VERSION);
        return false;
    }
    head->app_elf_sha256[64] = '\0';
    if (strcmp(head->app_elf_sha256, app_sha256()) != 0) {
        ESP_LOGW(TAG, "%s: made for another build of the app (%.16s, this app is %.16s)", path,
                 head->app_elf_sha256, app_sha256());
        return false;
    }
    if (head->link_address != (uint32_t)crispy_engine_area) {
        ESP_LOGW(TAG, "%s: linked for %08lx, the area is at %p", path, (unsigned long)head->link_address,
                 crispy_engine_area);
        return false;
    }
    if (head->end - head->link_address > sizeof(crispy_engine_area) || head->file_end > head->end) {
        ESP_LOGW(TAG, "%s: %lu bytes, the area has %u", path, (unsigned long)(head->end - head->link_address),
                 (unsigned)sizeof(crispy_engine_area));
        return false;
    }
    return true;
}

static bool load_from(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return false;
    }
    crispy_engine_head_t head;
    bool                 ok = read_head(f, path, &head);
    size_t               file_size = 0, mem_size = 0;
    if (ok) {
        file_size = head.file_end - head.link_address;
        mem_size  = head.end - head.link_address;
        fseek(f, 0, SEEK_SET);
        const size_t got = fread(crispy_engine_area, 1, file_size, f);
        if (got != file_size) {
            ESP_LOGE(TAG, "%s: read %u of %u bytes", path, (unsigned)got, (unsigned)file_size);
            ok = false;
        }
    }
    fclose(f);
    if (!ok) {
        memset(crispy_engine_area, 0, sizeof(crispy_engine_head_t));
        return false;
    }
    memset(crispy_engine_area + file_size, 0, mem_size - file_size);
    // The image is code: write it back from the data cache, and drop what
    // the instruction cache may hold for these addresses.
    const size_t sync_size = (mem_size + 127) & ~(size_t)127;
    __asm__ volatile("fence rw, rw" ::: "memory");
    if (esp_cache_msync(crispy_engine_area, sync_size, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA) !=
            ESP_OK ||
        esp_cache_msync(crispy_engine_area, sync_size, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_INST) !=
            ESP_OK) {
        ESP_LOGE(TAG, "%s: cache sync of the engine area failed", path);
        memset(crispy_engine_area, 0, sizeof(crispy_engine_head_t));
        return false;
    }
    __asm__ volatile("fence.i" ::: "memory");
    ESP_LOGI(TAG, "%s: loaded, %u bytes (%u with .bss, area %u)", path, (unsigned)file_size, (unsigned)mem_size,
             (unsigned)sizeof(crispy_engine_area));
    return true;
}

const crispy_engine_head_t* crispy_engine_load(const char* engine) {
    if (loaded != NULL) {
        return strcmp(loaded->name, engine) == 0 ? loaded : NULL;
    }
    for (size_t i = 0; i < sizeof(engine_dirs) / sizeof(engine_dirs[0]); i++) {
        char path[64];
        snprintf(path, sizeof(path), "%s/%s.plg", engine_dirs[i], engine);
        if (load_from(path)) {
            loaded = (const crispy_engine_head_t*)crispy_engine_area;
            for (const crispy_engine_func_t* c = loaded->ctors; c < loaded->ctors_end; c++) {
                (*c)();
            }
            return loaded;
        }
    }
    ESP_LOGE(TAG, "No %s.plg of this build in %s, %s or %s", engine, engine_dirs[0], engine_dirs[1],
             engine_dirs[2]);
    return NULL;
}

const crispy_engine_head_t* crispy_engine(void) {
    return loaded;
}
