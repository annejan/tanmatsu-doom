// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The SDL mutex and condition names that crispy's opl/opl.c uses in
// OPL_Delay(). port/opl_tanmatsu.c has them.
#pragma once

typedef struct SDL_mutex SDL_mutex;
typedef struct SDL_cond  SDL_cond;

SDL_mutex* SDL_CreateMutex(void);
void       SDL_DestroyMutex(SDL_mutex* m);
int        SDL_LockMutex(SDL_mutex* m);
int        SDL_UnlockMutex(SDL_mutex* m);
SDL_cond*  SDL_CreateCond(void);
void       SDL_DestroyCond(SDL_cond* c);
int        SDL_CondSignal(SDL_cond* c);
int        SDL_CondWait(SDL_cond* c, SDL_mutex* m);
