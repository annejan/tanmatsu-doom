// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The badge's game picker (main/game_picker.c) in the PC test, and the
// arguments that main/main.c makes from the choice.

#include <stdlib.h>
#include <string.h>
#include "../../main/game_picker.c"

int host_pick(int argc, char** argv, int size) {
    static game_choice_t c;
    if (!game_picker_choose(&c)) {
        printf("HOST: left the picker\n");
        exit(0);
    }
    printf("HOST: picked %s: %s, %s, adds \"%s\"\n", c.engine, c.title, c.iwad, c.addons);
    if (strcmp(c.engine, HOST_ENGINE) != 0) {
        printf("HOST: this build has the engine %s only\n", HOST_ENGINE);
        exit(0);
    }
    mkdir(c.folder, 0777);
    const char* add[] = {"-iwad",        c.iwad,        "-savedir", c.folder, "-config", c.config,
                         "-extraconfig", c.extraconfig, "-mb",      "16"};
    for (size_t i = 0; i < sizeof(add) / sizeof(add[0]) && argc < size - 1; i++) {
        argv[argc++] = (char*)add[i];
    }
    return argc;
}
