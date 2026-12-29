// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// An engine plugin: Crispy Doom, Heretic, Hexen or Strife with the port
// layer, in one raw image (doom.plg, heretic.plg, hexen.plg, strife.plg). It is linked to run at
// the address of the app's engine area, against the app's own symbols
// (plugin/link_plugin.py, plugin.ld): loading it is a copy, with no
// relocation and no symbol table. The head is its first bytes; the app
// checks it, then calls the engine through it. Scheme from tanmatsu-scummvm
// (components/scummvm/plugin).

#pragma once

#include <stdbool.h>
#include <stdint.h>

#define CRISPY_ENGINE_MAGIC        0x4e474543u  // "CEGN"
#define CRISPY_ENGINE_HEAD_VERSION 1u
// The placeholder that link_plugin.py replaces with the app's ELF SHA-256.
#define CRISPY_ENGINE_SHA_PLACEHOLDER "crispy-engine-sha-placeholder-0123456789abcdef0123456789abcdef01"

typedef void (*crispy_engine_func_t)(void);

typedef struct {
    uint32_t magic;
    uint32_t head_version;
    // The SHA-256 of the app's ELF file that the plugin was linked against,
    // in hex. A plugin calls the app's functions at fixed addresses: with
    // any other build of the app it would crash.
    char     app_elf_sha256[65];
    char     name[15];      // "doom", "heretic", "hexen" or "strife"
    uint32_t link_address;  // where the image must be: the engine area
    uint32_t file_end;      // link_address + the size of the file
    uint32_t end;           // file_end + .bss
    const crispy_engine_func_t* ctors;
    const crispy_engine_func_t* ctors_end;

    // The engine, for main.c
    void (*main)(int argc, char** argv);         // i_main_tanmatsu.c: D_DoomMain
    void (*sound_start)(const char* tmpdir);     // i_sound_tanmatsu.c
    void (*sound_stop)(void);
    void (*stop_input)(void);                    // i_input_tanmatsu.c: USB host
    void (*request_quit)(void);                  // quit on the next tic
    volatile uint32_t* frames;                   // i_video_tanmatsu.c: for the heartbeat
    volatile int64_t*  convert_us;
} crispy_engine_head_t;

// The app's side (crispy_engine.c). Loads <engine>.plg from the first of
// the folders that has it, checks the head, copies the image to the engine
// area and runs its constructors. NULL, with the reason in the log, when
// there is none that fits this build.
const crispy_engine_head_t* crispy_engine_load(const char* engine);

// The loaded engine, or NULL.
const crispy_engine_head_t* crispy_engine(void);
