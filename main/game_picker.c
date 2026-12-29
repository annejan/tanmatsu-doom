// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game picker. Before the engine starts it reads the game's folder on
// the card (/sd/doom, /sd/heretic, /sd/hexen, /sd/strife) and finds the IWADs
// it knows, in upper or lower case (Steam ships DOOM.WAD, DOOM2.WAD). One
// game: it starts. More: a list on the panel, chosen with the arrows and
// Enter; the last choice is kept in /sd/doom/last.txt. None: a screen that
// says which files go where, until a key is pressed, then back to the launcher.
//
// Add-ons: crispy loads SIGIL and SIGIL II next to doom.wad, and No Rest for
// the Living and the Master Levels next to doom2.wad, by itself, as extra
// episodes in its menu (crispy-doom src/doom/d_pwad.c). The list names them.
// A Sigil II under a name crispy does not know (sigil2.wad) and Hexen's
// Deathkings (hexdd.wad) get entries of their own, with -file.
//
// Each entry has its own folder for its configuration and saves:
// /sd/doom/doom2/ and so on (main.c passes -savedir, -config, -extraconfig).
//
// The screens are drawn with an 8x8 font into a 400x240 RGB565 picture that
// tpk_display scales by 2 onto the 800x480 panel. The list has the games of
// all four engines; main.c loads the chosen game's engine.

#include "game_picker.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "bsp/input.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "font8x8.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "tpk_display.h"

static char const TAG[] = "picker";

#define STATE_DIR "/sd/doom"  // the app's folder: last.txt, the log, args.txt

typedef struct {
    const char* engine;  // "doom", "heretic", "hexen" or "strife"
    const char* dir;     // where the files are
    const char* iwad;    // the IWAD, any case
    const char* addon;   // a PWAD that must be there too, passed with -file; NULL for none
    const char* unless;  // NULL, or a file that makes this entry needless (crispy loads it by itself)
    const char* unless2;
    const char* id;      // the entry's folder in dir, and its name in last.txt
    const char* title;
} entry_t;

static const entry_t entries[] = {
    {"doom", "/sd/doom", "doom.wad", NULL, NULL, NULL, "doom", "The Ultimate Doom"},
    {"doom", "/sd/doom", "doom.wad", "sigil2.wad", "SIGIL_II_V1_0.WAD", "SIGIL_II_MP3_V1_0.WAD", "doom-sigil2",
     "The Ultimate Doom + SIGIL II"},
    {"doom", "/sd/doom", "doom2.wad", NULL, NULL, NULL, "doom2", "Doom II: Hell on Earth"},
    {"doom", "/sd/doom", "tnt.wad", NULL, NULL, NULL, "tnt", "Final Doom: TNT: Evilution"},
    {"doom", "/sd/doom", "plutonia.wad", NULL, NULL, NULL, "plutonia", "Final Doom: The Plutonia Experiment"},
    {"doom", "/sd/doom", "doom1.wad", NULL, NULL, NULL, "doom1", "Doom (shareware)"},
    {"doom", "/sd/doom", "freedoom1.wad", NULL, NULL, NULL, "freedoom1", "Freedoom: Phase 1"},
    {"doom", "/sd/doom", "freedoom2.wad", NULL, NULL, NULL, "freedoom2", "Freedoom: Phase 2"},
    {"heretic", "/sd/heretic", "heretic.wad", NULL, NULL, NULL, "heretic", "Heretic"},
    {"heretic", "/sd/heretic", "heretic1.wad", NULL, NULL, NULL, "heretic1", "Heretic (shareware)"},
    {"hexen", "/sd/hexen", "hexen.wad", NULL, NULL, NULL, "hexen", "Hexen: Beyond Heretic"},
    {"hexen", "/sd/hexen", "hexen.wad", "hexdd.wad", NULL, NULL, "hexdd", "Hexen: Deathkings of the Dark Citadel"},
    {"strife", "/sd/strife", "strife1.wad", NULL, NULL, NULL, "strife1", "Strife: Quest for the Sigil"},
};
#define ENTRY_COUNT (sizeof(entries) / sizeof(entries[0]))

// What crispy loads by itself next to an IWAD, for the list and the log.
typedef struct {
    const char* iwad;
    const char* label;
    const char* names[5];  // any one of these
} sideload_t;

static const sideload_t sideloads[] = {
    {"doom.wad", "SIGIL", {"SIGIL_V1_23_REG.wad", "SIGIL_V1_23.wad", "SIGIL_v1_21.wad", "SIGIL_v1_2.wad", "SIGIL.wad"}},
    {"doom.wad", "SIGIL II", {"SIGIL_II_MP3_V1_0.WAD", "SIGIL_II_V1_0.WAD"}},
    {"doom2.wad", "No Rest for the Living", {"NERVE.WAD"}},
    {"doom2.wad", "Master Levels", {"MASTERLEVELS.WAD", "ATTACK.WAD"}},
    {"strife1.wad", "spoken conversations", {"voices.wad"}},
};

typedef struct {
    const char* config;       // the engine's main configuration file
    const char* extraconfig;  // crispy's own
} config_names_t;

static config_names_t config_names(const char* engine) {
    if (strcmp(engine, "heretic") == 0) {
        return (config_names_t){"heretic.cfg", "crispy-heretic.cfg"};
    }
    if (strcmp(engine, "hexen") == 0) {
        return (config_names_t){"hexen.cfg", "crispy-hexen.cfg"};
    }
    if (strcmp(engine, "strife") == 0) {
        return (config_names_t){"strife.cfg", "crispy-strife.cfg"};
    }
    return (config_names_t){"default.cfg", "crispy-doom.cfg"};
}

// ---------------------------------------------------------------------------
// The files in a folder that the tables above name, read once, looked up
// without regard to case.

#define MAX_FILES 32
static char        dir_files[MAX_FILES][32];
static int         dir_count;
static const char* dir_read;

static bool wanted_name(const char* name) {
    for (size_t i = 0; i < ENTRY_COUNT; i++) {
        const entry_t* e = &entries[i];
        if (strcasecmp(name, e->iwad) == 0 || (e->addon && strcasecmp(name, e->addon) == 0) ||
            (e->unless && strcasecmp(name, e->unless) == 0) || (e->unless2 && strcasecmp(name, e->unless2) == 0)) {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(sideloads) / sizeof(sideloads[0]); i++) {
        for (int n = 0; n < 5 && sideloads[i].names[n] != NULL; n++) {
            if (strcasecmp(name, sideloads[i].names[n]) == 0) {
                return true;
            }
        }
    }
    return false;
}

static void read_dir(const char* dir) {
    if (dir_read != NULL && strcmp(dir_read, dir) == 0) {
        return;
    }
    dir_read  = dir;
    dir_count = 0;
    DIR* d    = opendir(dir);
    if (d == NULL) {
        return;
    }
    struct dirent* e;
    while ((e = readdir(d)) != NULL && dir_count < MAX_FILES) {
        if (strlen(e->d_name) < sizeof(dir_files[0]) && wanted_name(e->d_name)) {
            strcpy(dir_files[dir_count++], e->d_name);
        }
    }
    closedir(d);
}

// The name as it is on the card, or NULL.
static const char* find_file(const char* dir, const char* name) {
    if (name == NULL) {
        return NULL;
    }
    read_dir(dir);
    for (int i = 0; i < dir_count; i++) {
        if (strcasecmp(dir_files[i], name) == 0) {
            return dir_files[i];
        }
    }
    return NULL;
}

static void sideload_labels(const entry_t* e, char* out, size_t size) {
    out[0] = '\0';
    if (e->addon != NULL) {
        return;
    }
    for (size_t i = 0; i < sizeof(sideloads) / sizeof(sideloads[0]); i++) {
        if (strcasecmp(sideloads[i].iwad, e->iwad) != 0) {
            continue;
        }
        for (int n = 0; n < 5 && sideloads[i].names[n] != NULL; n++) {
            if (find_file(e->dir, sideloads[i].names[n]) != NULL) {
                if (out[0] != '\0') {
                    strlcat(out, ", ", size);
                }
                strlcat(out, sideloads[i].label, size);
                break;
            }
        }
    }
}

// Indexes into entries[] of the games on the card.
static int find_games(int* found) {
    int count = 0;
    for (size_t i = 0; i < ENTRY_COUNT; i++) {
        const entry_t* e = &entries[i];
        if (find_file(e->dir, e->iwad) == NULL) {
            continue;
        }
        if (e->addon != NULL && find_file(e->dir, e->addon) == NULL) {
            continue;
        }
        if (find_file(e->dir, e->unless) != NULL || find_file(e->dir, e->unless2) != NULL) {
            continue;
        }
        found[count++] = (int)i;
    }
    return count;
}

static void fill_choice(const entry_t* e, game_choice_t* out) {
    memset(out, 0, sizeof(*out));
    out->engine = e->engine;
    out->title  = e->title;
    snprintf(out->iwad, sizeof(out->iwad), "%.31s/%.31s", e->dir, find_file(e->dir, e->iwad));
    if (e->addon != NULL) {
        snprintf(out->file, sizeof(out->file), "%.31s/%.31s", e->dir, find_file(e->dir, e->addon));
    }
    snprintf(out->folder, sizeof(out->folder), "%.31s/%.31s", e->dir, e->id);
    const config_names_t names = config_names(e->engine);
    snprintf(out->config, sizeof(out->config), "%.63s/%.31s", out->folder, names.config);
    snprintf(out->extraconfig, sizeof(out->extraconfig), "%.63s/%.31s", out->folder, names.extraconfig);
    sideload_labels(e, out->addons, sizeof(out->addons));
}

// The engine for an IWAD: by its name in the table, else by its folder.
static const char* engine_for_iwad(const char* dir, const char* base) {
    for (size_t i = 0; i < ENTRY_COUNT; i++) {
        if (strcasecmp(entries[i].iwad, base) == 0) {
            return entries[i].engine;
        }
    }
    for (size_t i = 0; i < ENTRY_COUNT; i++) {
        if (strcmp(entries[i].dir, dir) == 0) {
            return entries[i].engine;
        }
    }
    return "doom";
}

bool game_picker_folder_for_iwad(const char* iwad_path, game_choice_t* out) {
    const char* slash = strrchr(iwad_path, '/');
    const char* base  = slash != NULL ? slash + 1 : iwad_path;
    const char* dot   = strrchr(base, '.');
    const size_t stem = dot != NULL ? (size_t)(dot - base) : strlen(base);
    if (slash == NULL || stem == 0 || stem > 24) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->title = base;
    snprintf(out->iwad, sizeof(out->iwad), "%.95s", iwad_path);
    char dir[64];
    snprintf(dir, sizeof(dir), "%.*s", (int)(slash - iwad_path), iwad_path);
    out->engine = engine_for_iwad(dir, base);
    // The same folder the picker gives this IWAD: its name in lower case.
    int n = snprintf(out->folder, sizeof(out->folder), "%.*s/", (int)(slash - iwad_path), iwad_path);
    if (n < 0 || n + (int)stem >= (int)sizeof(out->folder)) {
        return false;
    }
    for (size_t i = 0; i < stem && n < (int)sizeof(out->folder) - 1; i++) {
        char c          = base[i];
        out->folder[n++] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    }
    out->folder[n]             = '\0';
    const config_names_t names = config_names(out->engine);
    snprintf(out->config, sizeof(out->config), "%.63s/%.31s", out->folder, names.config);
    snprintf(out->extraconfig, sizeof(out->extraconfig), "%.63s/%.31s", out->folder, names.extraconfig);
    return true;
}

// ---------------------------------------------------------------------------
// Drawing

#define PIC_W 400
#define PIC_H 240

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define COLOUR_BG       RGB565(0, 0, 0)
#define COLOUR_TITLE    RGB565(220, 40, 30)
#define COLOUR_TEXT     RGB565(230, 230, 230)
#define COLOUR_DIM      RGB565(140, 140, 140)
#define COLOUR_BAR      RGB565(110, 20, 15)
#define COLOUR_NOTE     RGB565(230, 190, 90)

static uint16_t* pic;
static bool      display_ready;

static bool screen_begin(void) {
    if (!display_ready) {
        pic = tpk_display_alloc_buffer(PIC_W, PIC_H);
        if (pic == NULL) {
            return false;
        }
        tpk_display_set_pixel_aspect(1.0f);
        if (tpk_display_init(PIC_W, PIC_H) != ESP_OK) {
            return false;
        }
        display_ready = true;
    }
    for (int i = 0; i < PIC_W * PIC_H; i++) {
        pic[i] = COLOUR_BG;
    }
    return true;
}

static void fill_rect(int x, int y, int w, int h, uint16_t colour) {
    for (int j = y; j < y + h && j < PIC_H; j++) {
        for (int i = x; i < x + w && i < PIC_W; i++) {
            if (i >= 0 && j >= 0) {
                pic[j * PIC_W + i] = colour;
            }
        }
    }
}

static void draw_text(int x, int y, const char* s, uint16_t colour, int scale) {
    for (; *s != '\0'; s++, x += 8 * scale) {
        const unsigned char c = (unsigned char)*s;
        if (c < 0x20 || c > 0x7E) {
            continue;
        }
        if (x + 8 * scale > PIC_W) {
            break;  // clipped at the right edge
        }
        const uint8_t* glyph = font8x8[c - 0x20];
        for (int row = 0; row < 8; row++) {
            for (int col = 0; col < 8; col++) {
                if (glyph[row] & (1 << col)) {
                    fill_rect(x + col * scale, y + row * scale, scale, scale, colour);
                }
            }
        }
    }
}

static void draw_header(void) {
    draw_text(0, 8, "DOOM HERETIC HEXEN STRIFE", COLOUR_TITLE, 2);  // the full width
}

static void screen_end(const char* footer) {
    fill_rect(0, PIC_H - 18, PIC_W, 1, COLOUR_DIM);
    draw_text(8, PIC_H - 12, footer, COLOUR_DIM, 1);
    tpk_display_present(pic);  // returns once the PPA has read the picture
}

// Rows of the list on one screen; more scroll.
#define LIST_ROWS 10

static void show_list(const int* found, int count, int selected) {
    ESP_LOGI(TAG, "%d of %d: %s", selected + 1, count, entries[found[selected]].title);
    if (!screen_begin()) {
        return;
    }
    draw_header();
    draw_text(8, 32, "Which game?", COLOUR_DIM, 1);
    int first = 0;
    if (count > LIST_ROWS) {
        first = selected - LIST_ROWS / 2;
        first = first < 0 ? 0 : first > count - LIST_ROWS ? count - LIST_ROWS : first;
        char more[32];
        snprintf(more, sizeof(more), "%d of %d", selected + 1, count);
        draw_text(PIC_W - 8 - 8 * (int)strlen(more), 32, more, COLOUR_DIM, 1);
    }
    int y = 48;
    for (int i = first; i < count && i < first + LIST_ROWS; i++, y += 14) {
        if (i == selected) {
            fill_rect(4, y - 3, PIC_W - 8, 14, COLOUR_BAR);
        }
        draw_text(12, y, entries[found[i]].title, i == selected ? COLOUR_TEXT : COLOUR_DIM, 1);
    }
    game_choice_t c;
    fill_choice(&entries[found[selected]], &c);
    y += 8;
    if (c.addons[0] != '\0') {
        char line[128];
        snprintf(line, sizeof(line), "With: %.96s", c.addons);
        draw_text(8, y, line, COLOUR_NOTE, 1);
        y += 12;
    }
    char line[128];
    snprintf(line, sizeof(line), "Saves: %.63s", c.folder);
    draw_text(8, y, line, COLOUR_DIM, 1);
    screen_end("Up/Down: choose  Enter: start  Esc: leave");
}

static const char* const help[] = {
    "Copy the games' IWADs to the SD card:",
    "",
    "/sd/doom/     doom1.wad (shareware), doom.wad,",
    "              doom2.wad, tnt.wad, plutonia.wad,",
    "              freedoom1.wad, freedoom2.wad",
    "  add-ons:    SIGIL, SIGIL II (with doom.wad),",
    "              nerve.wad, masterlevels.wad (doom2)",
    "/sd/heretic/  heretic.wad or heretic1.wad",
    "/sd/hexen/    hexen.wad, and hexdd.wad for",
    "              Deathkings of the Dark Citadel",
    "/sd/strife/   strife1.wad and voices.wad",
    "",
    "Upper or lower case names both work.",
    NULL,
};

static void show_not_found(void) {
    if (!screen_begin()) {
        return;
    }
    draw_header();
    draw_text(8, 32, "Game data not found.", COLOUR_NOTE, 1);
    int y = 52;
    for (int i = 0; help[i] != NULL; i++, y += 12) {
        draw_text(8, y, help[i], COLOUR_TEXT, 1);
    }
    screen_end("Press a key to return to the launcher");
}

static void show_starting(const char* title) {
    if (!display_ready || !screen_begin()) {
        return;  // the engine draws its own first picture
    }
    draw_header();
    draw_text(8, 48, "Starting", COLOUR_DIM, 1);
    draw_text(8, 64, title, COLOUR_TEXT, 1);
    screen_end("Power button: leave the game");
}

// ---------------------------------------------------------------------------
// Input: the BSP queue, before the engine's input task takes it over.

static QueueHandle_t input_queue(void) {
    QueueHandle_t q = NULL;
    bsp_input_get_queue(&q);
    return q;
}

static bool is_power(const bsp_input_event_t* ev) {
    return ev->type == INPUT_EVENT_TYPE_ACTION && ev->args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON &&
           ev->args_action.state;
}

// A new key press, after the keys of the launcher are let go.
static void wait_for_key(void) {
    QueueHandle_t q = input_queue();
    if (q == NULL) {
        vTaskDelay(pdMS_TO_TICKS(10000));
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(500));
    xQueueReset(q);
    bsp_input_event_t ev;
    while (xQueueReceive(q, &ev, portMAX_DELAY) == pdTRUE) {
        if (is_power(&ev)) {
            return;
        }
        if (ev.type == INPUT_EVENT_TYPE_SCANCODE &&
            (ev.args_scancode.scancode & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0) {
            return;
        }
    }
}

// The place in found[] of the game to start, or -1 to leave.
static int choose(const int* found, int count, int selected) {
    QueueHandle_t q = input_queue();
    show_list(found, count, selected);
    if (q == NULL) {
        return selected;
    }
    vTaskDelay(pdMS_TO_TICKS(300));  // the key that started the app is not an answer
    xQueueReset(q);
    for (;;) {
        bsp_input_event_t ev;
        if (xQueueReceive(q, &ev, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (is_power(&ev)) {
            return -1;
        }
        if (ev.type != INPUT_EVENT_TYPE_NAVIGATION || !ev.args_navigation.state) {
            continue;
        }
        switch (ev.args_navigation.key) {
            case BSP_INPUT_NAVIGATION_KEY_UP:
                selected = (selected + count - 1) % count;
                show_list(found, count, selected);
                break;
            case BSP_INPUT_NAVIGATION_KEY_DOWN:
                selected = (selected + 1) % count;
                show_list(found, count, selected);
                break;
            case BSP_INPUT_NAVIGATION_KEY_RETURN:
            case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
            case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
            case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
                return selected;
            case BSP_INPUT_NAVIGATION_KEY_ESC:
                return -1;
            default:
                break;
        }
    }
}

// ---------------------------------------------------------------------------
// The last choice

#define LAST_PATH STATE_DIR "/last.txt"

static int read_last(const int* found, int count) {
    char  id[32] = "";
    FILE* f      = fopen(LAST_PATH, "r");
    if (f == NULL) {
        return 0;
    }
    if (fgets(id, sizeof(id), f) != NULL) {
        id[strcspn(id, "\r\n")] = '\0';
    }
    fclose(f);
    for (int i = 0; i < count; i++) {
        if (strcmp(entries[found[i]].id, id) == 0) {
            return i;
        }
    }
    return 0;
}

static void write_last(const entry_t* e) {
    FILE* f = fopen(LAST_PATH, "w");
    if (f != NULL) {
        fprintf(f, "%s\n", e->id);
        fclose(f);
    }
}

// ---------------------------------------------------------------------------

static void release_display(void) {
    if (pic != NULL) {
        tpk_display_present_wait_ms(500);
        heap_caps_free(pic);
        pic = NULL;
    }
}

bool game_picker_choose(game_choice_t* out) {
    int found[ENTRY_COUNT];
    int count = find_games(found);
    ESP_LOGI(TAG, "%d game(s) on the card", count);
    if (count == 0) {
        show_not_found();
        wait_for_key();
        release_display();
        return false;
    }
    int chosen = 0;
    if (count > 1) {
        chosen = choose(found, count, read_last(found, count));
        if (chosen < 0) {
            release_display();
            return false;
        }
        write_last(&entries[found[chosen]]);
    }
    const entry_t* e = &entries[found[chosen]];
    fill_choice(e, out);
    show_starting(e->title);
    release_display();
    return true;
}

void game_picker_show_error(const char* problem, const char* detail) {
    ESP_LOGE(TAG, "%s %s", problem, detail);
    if (screen_begin()) {
        draw_header();
        draw_text(8, 32, problem, COLOUR_NOTE, 1);
        draw_text(8, 52, detail, COLOUR_TEXT, 1);
        draw_text(8, 76, "Install the app again, or copy the .plg", COLOUR_TEXT, 1);
        draw_text(8, 88, "files of this build to /sd/doom/engines/.", COLOUR_TEXT, 1);
        screen_end("Press a key to return to the launcher");
    }
    wait_for_key();
    release_display();
}
