// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Sound for the shootout: none. Crispy Doom's i_sound.c stays as it is and
// picks a module; the modules here never start, so the game runs silent.
// The variables that the left-out SDL, OPL and music pack files defined are
// here, so that the configuration file keeps them.

#include <stddef.h>

#include "doomtype.h"
#include "i_sound.h"

char* snd_dmxoption         = "-opl3";
int   opl_io_port           = 0x388;
char* music_pack_path       = "";
char* timidity_cfg_path     = "";
int   use_libsamplerate     = 0;
float libsamplerate_scale   = 1.0f;

static boolean no_sound(GameMission_t mission) {
    return false;
}
static boolean no_music(void) {
    return false;
}

const sound_module_t sound_pcsound_module = {
    .sound_devices     = NULL,
    .num_sound_devices = 0,
    .Init              = no_sound,
};

const music_module_t music_opl_module = {
    .sound_devices     = NULL,
    .num_sound_devices = 0,
    .Init              = no_music,
};

const music_module_t music_pack_module = {
    .sound_devices     = NULL,
    .num_sound_devices = 0,
    .Init              = no_music,
};

void I_SetOPLDriverVer(opl_driver_ver_t ver) {}

void I_OPL_DevMessages(char* result, size_t result_len) {
    if (result_len > 0) {
        result[0] = '\0';
    }
}

void I_InitTimidityConfig(void) {}
