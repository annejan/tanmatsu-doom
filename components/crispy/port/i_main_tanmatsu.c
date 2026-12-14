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
    // The badge's defaults, before the configuration file is read: 320x200
    // drawn 400 wide fills the 800x480 panel, and frames are interpolated
    // between the 35 Hz tics up to the panel's 60 Hz. The menu changes them
    // and the configuration file keeps them.
    crispy->hires      = 0;
    crispy->widescreen = RATIO_MATCH_SCREEN;
    crispy->uncapped   = 1;
    crispy->fpslimit   = 60;
    crispy->sdlversion = "none";
    crispy->platform   = "Tanmatsu";

    I_TanmatsuAllocScreens();
    M_FindResponseFile();
    M_SetExeDir();

    D_DoomMain();
}
