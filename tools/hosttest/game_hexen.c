// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What a test script can read in Hexen (host.c): enough to compare memory.

#include <stdbool.h>
#include <string.h>

#include "h2def.h"
#include "z_zone.h"

int host_game_value(const char* name, bool* known) {
    *known = true;
    if (strcmp(name, "map") == 0) return gamemap;
    if (strcmp(name, "state") == 0) return gamestate;
    if (strcmp(name, "zone_free_kb") == 0) return Z_FreeMemory() / 1024;
    *known = false;
    return 0;
}

bool host_game_command(const char* cmd, char* args) {
    return false;
}
