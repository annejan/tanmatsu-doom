// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Platform functions that need textscreen (a text-mode window) upstream:
// the ENDOOM screen and the network game launcher. Neither exists here.

#include "doomtype.h"
#include "i_endoom.h"
#include "i_system.h"
#include "net_gui.h"

void I_Endoom(byte* data) {}

void NET_WaitForLaunch(void) {
    I_Error("Network games are not supported on the Tanmatsu");
}

// Hexen's 640x480x16 graphical start-up (i_videohr.c upstream): refused, so
// Hexen starts in text mode, on the console and the SD log.
#include "i_videohr.h"

boolean I_SetVideoModeHR(void) {
    return false;
}
void    I_UnsetVideoModeHR(void) {}
void    I_SetWindowTitleHR(const char* title) {}
void    I_ClearScreenHR(void) {}
void    I_SlamBlockHR(int x, int y, int w, int h, const byte* src) {}
void    I_SlamHR(const byte* buffer) {}
void    I_InitPaletteHR(void) {}
void    I_SetPaletteHR(const byte* palette) {}
void    I_FadeToPaletteHR(const byte* palette) {}
void    I_BlackPaletteHR(void) {}
boolean I_CheckAbortHR(void) {
    return false;
}

// CD music (Hexen): no CD.
#include "i_cdmus.h"

int  I_CDMusInit(void) {
    return -1;
}
void I_CDMusPrintStartup(void) {}
int  I_CDMusPlay(int track) {
    return -1;
}
int I_CDMusStop(void) {
    return -1;
}
int I_CDMusResume(void) {
    return -1;
}
int I_CDMusSetVolume(int volume) {
    return -1;
}
int I_CDMusFirstTrack(void) {
    return 0;
}
int I_CDMusLastTrack(void) {
    return 0;
}
int I_CDMusTrackLength(int track) {
    return 0;
}
