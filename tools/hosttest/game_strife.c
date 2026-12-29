// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What a test script can read and do inside Strife (host.c).
//
//     goto X Y ANGLE   put the player there
//     talk TYPE        put the player in front of the person with this
//                      conversation number (mobj type), looking at them
//     give GOLD        gold, for a purchase
//     hurt N           that much damage

#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "d_main.h"
#include "doomstat.h"
#include "g_game.h"
#include "m_menu.h"
#include "p_dialog.h"
#include "p_local.h"
#include "p_saveg.h"
#include "s_sound.h"
#include "tables.h"
#include "w_wad.h"
#include "z_zone.h"

extern boolean menuindialog;
extern int     saveStringEnter, quickSaveSlot, messageToPrint;
extern short   itemOn;
extern char    savegamestrings[10][SAVESTRINGSIZE];
extern boolean automapactive;
extern boolean st_dosizedisplay;

int host_game_value(const char* name, bool* known) {
    player_t* p = &players[consoleplayer];
    mobj_t*   m = p->mo;
    *known      = true;
#define V(n, v) if (strcmp(name, n) == 0) return (int)(v)
    V("state", gamestate);
    V("map", gamemap);
    V("tic", gametic);
    V("leveltime", leveltime);
    V("menu", menuactive);
    V("dialog", menuindialog);
    V("item", itemOn);
    V("box", messageToPrint);
    V("naming", saveStringEnter);
    V("namelen", quickSaveSlot < 0 ? -1 : (int)strlen(savegamestrings[quickSaveSlot]));
    V("name0", quickSaveSlot < 0 ? -1 : savegamestrings[quickSaveSlot][0]);
    V("automap", automapactive);
    V("usergame", usergame);
    V("demo", demoplayback);
    V("zone_free_kb", Z_FreeMemory() / 1024);
    V("zone_kb", Z_ZoneSize() / 1024);
    V("objective", strlen(mission_objective));
    V("message", p->message != NULL);
    V("popup", p->st_update);
    if (m == NULL) {
        return -1;
    }
    V("x", m->x >> FRACBITS);
    V("y", m->y >> FRACBITS);
    V("z", (m->z - m->floorz) >> FRACBITS);
    V("angle", m->angle / (ANG45 / 45));
    V("health", p->health);
    V("alive", p->playerstate == PST_LIVE);
    V("armor", p->armorpoints);
    V("accuracy", p->accuracy);
    V("stamina", p->stamina);
    V("quest", p->questflags);
    V("pitch", p->pitch);
    V("weapon", p->readyweapon);
    V("items", p->numinventory);
    V("cursor", p->inventorycursor);
    V("bolts", p->ammo[am_elecbolts]);
    V("gold", P_PlayerHasItem(p, MT_MONY_1));
#undef V
    *known = false;
    return 0;
}

static void place(fixed_t x, fixed_t y, angle_t angle) {
    mobj_t* m = players[consoleplayer].mo;
    if (!P_TeleportMove(m, x, y)) {
        printf("HOST: no room at %d %d\n", x >> FRACBITS, y >> FRACBITS);
    }
    m->z     = m->floorz;
    m->angle = angle;
    m->momx = m->momy = 0;
    // No sliding between the old place and the new one.
    m->interp = false;
}

bool host_game_command(const char* cmd, char* args) {
    int a = 0, b = 0, c = 0;
    sscanf(args, "%d %d %d", &a, &b, &c);
    if (strcmp(cmd, "goto") == 0) {
        place(a * FRACUNIT, b * FRACUNIT, (unsigned)c * (ANG45 / 45));
        return true;
    }
    if (strcmp(cmd, "give") == 0) {
        for (int i = 0; i < a; i++) {
            P_GiveItemToPlayer(&players[consoleplayer], SPR_COIN, MT_MONY_1);
        }
        return true;
    }
    if (strcmp(cmd, "hurt") == 0) {
        P_DamageMobj(players[consoleplayer].mo, NULL, NULL, a);
        return true;
    }
    if (strcmp(cmd, "talk") == 0) {
        for (thinker_t* t = thinkercap.next; t != &thinkercap; t = t->next) {
            mobj_t* o = (mobj_t*)t;
            if (t->function.acp1 != (actionf_p1)P_MobjThinker || o->type != a || o->health <= 0) {
                continue;
            }
            const int     fine = o->angle >> ANGLETOFINESHIFT;
            const fixed_t d    = 52;
            place(o->x + d * finecosine[fine], o->y + d * finesine[fine], o->angle + ANG180);
            return true;
        }
        printf("HOST: nobody of type %d here\n", a);
        return true;
    }
    return false;
}
