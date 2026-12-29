// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Strife's save slots, made safe for a full card and a power cut.
//
// A slot is a folder: strfsav0.ssg to strfsav5.ssg, with a file for each map
// the player has been on ("2", "3"), "here" (the current map as it was on
// arrival), "current" (its number), "name" and "mis_obj" (the objective).
// strfsav6.ssg is the game that is being played. Upstream empties the slot,
// copies the played game into it, and writes the current map one tic later;
// it does not look at write errors. A full card or a power cut in between
// loses the old save and the new one.
//
// Here a save is made in strfsav<n>.new. When every file is written and
// closed without an error, two renames put it in the slot's place:
//     strfsav<n>.ssg to strfsav<n>.old, strfsav<n>.new to strfsav<n>.ssg
// and strfsav<n>.old is deleted. At the start, a slot that is missing (the
// power went between the two renames) comes back from strfsav<n>.new. If
// anything fails, the old slot stays and the player is told. Loading works
// the same way, with strfsav6: a load that fails leaves the played game as it
// was.
//
// The engine's files are upstream's: strife_hooks.h sends their calls here.

#include "strife/strife_port.h"

#include <dirent.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "d_main.h"
#include "doomstat.h"
#include "esp_log.h"
#include "g_game.h"
#include "m_menu.h"
#include "m_misc.h"
#include "m_saves.h"
#include "r_local.h"
#include "tpk_crashlog.h"
#include "z_zone.h"

static char const TAG[] = "save";

#define PATH_LEN     160
#define PLAYED_SLOT  6  // strfsav6.ssg: the game that is being played
#define NAME_LEN     32
#define CURRENT_LEN  4

void M_StartMessage(const char* string, void* routine, boolean input);

// The slot save that is under way. `staging` is empty when there is none.
static char    slot[PATH_LEN];     // strfsav<n>.ssg
static char    staging[PATH_LEN];  // strfsav<n>.new
static boolean slot_failed;        // a file of it could not be written
static boolean slot_written;       // its last file, the current map, is in place

static boolean stream_failed;  // the save file that was closed last
static boolean load_ok;        // the last LoadSlot()

static const char* box;      // for the player, as a message box
static const char* message;  // for the player, in the message line

// One user at a time: the save stream's buffer, or a copy. Aligned, so that
// the SD driver moves it in one go.
static char io_buffer[32 * 1024] __attribute__((aligned(128)));

// ---------------------------------------------------------------------------
// Files and folders

static boolean exists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static long file_size(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 ? (long)st.st_size : -1;
}

static void join(char* out, const char* dir, const char* name) {
    M_snprintf(out, PATH_LEN, "%s/%s", dir, name);
}

// strfsav<n>.ssg to strfsav<n><ext>.
static void sibling(char* out, const char* slot_path, const char* ext) {
    M_StringCopy(out, slot_path, PATH_LEN);
    char* dot = strrchr(out, '.');
    if (dot != NULL) {
        *dot = '\0';
    }
    M_StringConcat(out, ext, PATH_LEN);
}

static boolean remove_folder(const char* path) {
    // A second round for a file system whose readdir() skips entries when
    // others are deleted.
    for (int round = 0; round < 3 && exists(path); round++) {
        DIR* d = opendir(path);
        if (d == NULL) {
            return false;
        }
        struct dirent* e;
        while ((e = readdir(d)) != NULL) {
            char file[PATH_LEN];
            if (e->d_name[0] != '.') {
                join(file, path, e->d_name);
                unlink(file);
            }
        }
        closedir(d);
        if (rmdir(path) == 0) {
            return true;
        }
    }
    return !exists(path);
}

static boolean copy_file(const char* from, const char* to) {
    const int in = open(from, O_RDONLY);
    if (in < 0) {
        return false;
    }
    const int out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    boolean   ok  = out >= 0;
    while (ok) {
        const ssize_t n = read(in, io_buffer, sizeof(io_buffer));
        if (n <= 0) {
            ok = n == 0;
            break;
        }
        ok = write(out, io_buffer, n) == n;
        tpk_crashlog_progress();
    }
    close(in);
    if (out >= 0 && close(out) != 0) {
        ok = false;
    }
    return ok;
}

static boolean copy_folder(const char* from, const char* to) {
    DIR* d = opendir(from);
    if (d == NULL) {
        return false;
    }
    boolean        ok = true;
    struct dirent* e;
    while (ok && (e = readdir(d)) != NULL) {
        char source[PATH_LEN], target[PATH_LEN];
        if (e->d_name[0] != '.') {
            join(source, from, e->d_name);
            join(target, to, e->d_name);
            ok = copy_file(source, target);
            if (!ok) {
                ESP_LOGW(TAG, "%s: not copied to %s", source, target);
            }
        }
    }
    closedir(d);
    return ok;
}

// The files without which a slot cannot be loaded.
static boolean loadable(const char* path) {
    char    file[PATH_LEN], map[12];
    uint8_t number[CURRENT_LEN];
    join(file, path, "name");
    if (file_size(file) != NAME_LEN) {
        return false;
    }
    join(file, path, "current");
    FILE* f = fopen(file, "rb");
    if (f == NULL) {
        return false;
    }
    const boolean read_all = fread(number, 1, sizeof(number), f) == sizeof(number);
    fclose(f);
    if (!read_all) {
        return false;
    }
    M_snprintf(map, sizeof(map), "%d", number[0] | (number[1] << 8));
    join(file, path, map);
    return file_size(file) > 0;
}

// Puts <slot>.new in the slot's place.
static boolean swap_in(const char* slot_path) {
    char fresh[PATH_LEN], old[PATH_LEN];
    sibling(fresh, slot_path, ".new");
    sibling(old, slot_path, ".old");
    if (!remove_folder(old)) {
        return false;
    }
    if (exists(slot_path) && rename(slot_path, old) != 0) {
        return false;
    }
    if (rename(fresh, slot_path) != 0) {
        rename(old, slot_path);
        return false;
    }
    remove_folder(old);
    return true;
}

// ---------------------------------------------------------------------------
// At the start

void StrifeSave_CreateSaveDirs(const char* savedir) {
    for (int i = 0; i <= PLAYED_SLOT; i++) {
        char  path[PATH_LEN], fresh[PATH_LEN], old[PATH_LEN];
        char* made = M_SafeFilePath(savedir, M_MakeStrifeSaveDir(i, ""));
        M_StringCopy(path, made, sizeof(path));
        Z_Free(made);
        sibling(fresh, path, ".new");
        sibling(old, path, ".old");
        if (!exists(path)) {
            // Only a power cut between the two renames of swap_in() leaves
            // no slot: then the new one was complete.
            if (exists(fresh) && loadable(fresh) && rename(fresh, path) == 0) {
                ESP_LOGW(TAG, "%s: a save that was cut off is finished", path);
            } else if (exists(old) && rename(old, path) == 0) {
                ESP_LOGW(TAG, "%s: the older save is back", path);
            }
        }
        remove_folder(fresh);
        remove_folder(old);
    }
    M_CreateSaveDirs(savedir);
}

// ---------------------------------------------------------------------------
// Saving to a slot. The menu calls G_WriteSaveName(), which sets `savepath`
// to the slot, then BeginSlot() and FillSlot(). One tic later G_Ticker()
// writes the rest into `savepath`: "here", "mis_obj", "current" and the map.

static void set_savepath(const char* path) {
    const size_t size = strlen(path) + 1;
    if (savepath != NULL) {
        Z_Free(savepath);
    }
    savepath = Z_Malloc(size, PU_STATIC, NULL);  // the engine frees it
    M_StringCopy(savepath, path, size);
}

void StrifeSave_BeginSlot(void) {
    M_StringCopy(slot, savepath, sizeof(slot));
    sibling(staging, slot, ".new");
    slot_written = false;
    slot_failed  = !remove_folder(staging) || mkdir(staging, 0755) != 0;
    set_savepath(staging);
}

void StrifeSave_FillSlot(void) {
    if (!slot_failed) {
        slot_failed = !copy_folder(savepathtemp, staging);
    }
}

static boolean in_staging(const char* path) {
    const size_t n = strlen(staging);
    return n > 0 && strncmp(path, staging, n) == 0 && path[n] == '/';
}

static void write_failed(const char* path) {
    ESP_LOGE(TAG, "%s: not written", path);
    if (in_staging(path)) {
        slot_failed = true;
    } else {
        message = "SD card full? This place is not remembered.";
    }
}

static void finish_slot(void) {
    boolean ok = !slot_failed && loadable(staging);
    ok         = ok && swap_in(slot);
    if (ok) {
        ESP_LOGI(TAG, "%s: saved", slot);
    } else {
        ESP_LOGE(TAG, "%s: not saved, the older save stays", slot);
        remove_folder(staging);
        players[consoleplayer].message = NULL;  // the engine's "saved."
        message                        = NULL;  // the box says it
        box = "Not saved.\n\nIs the SD card full?\nYour older save is still there.";
    }
    staging[0] = '\0';
    set_savepath(slot);
}

// The end of G_DoSaveGame(), and of a load.
void StrifeSave_FillBackScreen(void) {
    if (staging[0] != '\0' && slot_written) {
        finish_slot();
    }
    R_FillBackScreen();
}

boolean StrifeSave_WriteFile(const char* name, const void* source, int length) {
    FILE*   f  = fopen(name, "wb");
    boolean ok = f != NULL;
    if (ok) {
        ok = fwrite(source, 1, length, f) == (size_t)length;
        // A small write waits in the stream's buffer: only fclose() tells.
        ok = fclose(f) == 0 && ok;
    }
    if (!ok) {
        write_failed(name);
    }
    return ok;
}

FILE* StrifeSave_Open(const char* name, const char* mode) {
    FILE* f = fopen(name, mode);
    if (f != NULL) {
        setvbuf(f, io_buffer, _IOFBF, sizeof(io_buffer));
    } else if (mode[0] == 'w') {
        // G_DoSaveGame() returns here with `gameaction` as it was, and
        // G_Ticker() would call it again without end.
        ESP_LOGE(TAG, "%s: cannot be opened", name);
        if (gameaction == ga_savegame) {
            gameaction  = ga_nothing;
            slot_failed = true;
            if (staging[0] != '\0') {
                finish_slot();
            }
        } else {
            write_failed(name);
        }
    }
    return f;
}

int StrifeSave_Close(FILE* f) {
    const boolean error = ferror(f) != 0;
    stream_failed       = fclose(f) != 0 || error;
    return stream_failed ? EOF : 0;
}

// G_DoSaveGame() deletes the old file, then renames the new one: Rename()
// does both, and only when the new file is good.
int StrifeSave_Remove(const char* path) {
    (void)path;
    return 0;
}

int StrifeSave_Rename(const char* from, const char* to) {
    slot_written = slot_written || in_staging(to);
    if (stream_failed) {
        remove(from);
        write_failed(to);
        return -1;
    }
    remove(to);
    if (rename(from, to) != 0) {
        remove(from);
        write_failed(to);
        return -1;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Loading a slot: the menu calls LoadSlot(), then ReadCurrent().

void StrifeSave_LoadSlot(void) {
    char fresh[PATH_LEN];
    staging[0] = '\0';
    load_ok    = false;
    if (!loadable(savepath)) {
        box = "This save is damaged.\nIt is not loaded.";
        return;
    }
    sibling(fresh, savepathtemp, ".new");
    load_ok = remove_folder(fresh) && mkdir(fresh, 0755) == 0 && copy_folder(savepath, fresh) &&
              swap_in(savepathtemp);
    if (!load_ok) {
        remove_folder(fresh);
        box = "Not loaded.\n\nIs the SD card full?";
    }
}

void StrifeSave_ReadCurrent(const char* path) {
    if (load_ok) {
        G_ReadCurrent(path);
    } else {
        ESP_LOGE(TAG, "%s: not loaded", path);
    }
}

// ---------------------------------------------------------------------------

void StrifeSave_Tick(void) {
    if (box != NULL && !menuactive) {
        M_StartMessage(box, NULL, false);
        box = NULL;
    }
    if (message != NULL && gamestate == GS_LEVEL && gameaction == ga_nothing) {
        players[consoleplayer].message = message;
        message                        = NULL;
    }
}
