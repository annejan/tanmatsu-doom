// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Crispy Doom's i_main.c for the Tanmatsu: main() without SDL. The app's
// main.c calls crispy_main() on the game task.

#include <stdlib.h>

#include "crispy.h"
#include "doomtype.h"
#include "m_argv.h"
#include "m_misc.h"

const char* const crispy_tanmatsu_game = CRISPY_GAME_NAME;

void D_DoomMain(void);
void I_TanmatsuAllocScreens(void);  // i_video_tanmatsu.c

void crispy_main(int argc, char** argv) {
    myargc = argc;
    myargv = malloc(argc * sizeof(char*));
    for (int i = 0; i < argc; i++) {
        myargv[i] = M_StringDuplicate(argv[i]);
    }
    crispy->sdlversion = "none";
    crispy->platform   = "Tanmatsu";

    I_TanmatsuAllocScreens();
    M_FindResponseFile();
    M_SetExeDir();

    D_DoomMain();
}
