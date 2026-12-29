// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game picker: before the engine starts, find the game data on the card,
// let the player choose when there is more than one game, and say where the
// files go when there is none. See game_picker.c.

#pragma once

#include <stdbool.h>

typedef struct {
    const char* engine;    // "doom", "heretic", "hexen" or "strife"
    const char* title;     // "Doom II: Hell on Earth"
    char        iwad[96];  // the IWAD as it is on the card, for -iwad
    char        file[96];  // an add-on for -file, or ""
    char        folder[64];  // the game's own folder: configuration and saves
    char        config[96];       // for -config
    char        extraconfig[96];  // for -extraconfig
    char        addons[96];  // what crispy loads by itself next to the IWAD, for the log
} game_choice_t;

// Finds the games on the card, of all four engines, and fills `out` with
// the one to start: the only one, or the one the player chose on the panel.
// False when there is none (after a screen that says where the files go)
// or the player wants to leave.
bool game_picker_choose(game_choice_t* out);

// The engine, per-game folder and configuration files for an IWAD given in
// args.txt, so that a game started from args.txt keeps the same saves as
// from the picker. False when the path has no folder.
bool game_picker_folder_for_iwad(const char* iwad_path, game_choice_t* out);

// A screen with a problem and a detail line, until a key is pressed.
void game_picker_show_error(const char* problem, const char* detail);
