// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The badge's volume keys: the codec's volume in steps of 5%, shown in the
// game's message line during play. Called from the game task (I_StartTic),
// so the player's message may be set here. main.c keeps the level between
// runs.

#include <stdio.h>

#include "esp_log.h"
#include "tpk_audio.h"

#if defined(CRISPY_GAME_DOOM) || defined(CRISPY_GAME_STRIFE)
#include "doomstat.h"
#elif defined(CRISPY_GAME_HERETIC)
#include "doomdef.h"
#include "p_local.h"
#elif defined(CRISPY_GAME_HEXEN)
#include "h2def.h"
#include "p_local.h"
#endif

#define VOLUME_STEP 5

void I_TanmatsuVolumeKey(int step) {
    int volume = tpk_audio_get_volume() + step * VOLUME_STEP;
    volume     = volume < 0 ? 0 : volume > 100 ? 100 : volume;
    tpk_audio_set_volume(volume);
    ESP_LOGI("volume", "%d%%%s", volume, gamestate == GS_LEVEL ? ", shown in the message line" : "");

    if (gamestate != GS_LEVEL) {
        return;
    }
    static char text[24];
    snprintf(text, sizeof(text), "VOLUME %d%%", volume);
#if defined(CRISPY_GAME_DOOM) || defined(CRISPY_GAME_STRIFE)
    players[consoleplayer].message = text;
#else
    P_SetMessage(&players[consoleplayer], text, true);
#endif
}
