// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A PC build of one engine with the port layer of the badge, for tests with a
// script and no window. The engine and components/crispy/port are the badge's
// own files; this file stands in for the badge: the clock, the SD card, the
// keyboard, a USB gamepad and mouse, the display and the sound output.
//
//     hosttest --sd DIR --script FILE [--pick] [engine arguments]
//
// The clock is the program's own: it runs only when the game waits, so a run
// is as fast as the PC and always the same. A script has one command a line:
// the milliseconds since the command before it, then the command (run()
// below). A failed "expect" ends the run with status 1.

#define HOST_FS_ITSELF
#include "host_fs.h"

#include <errno.h>
#include <malloc.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "badge_hid_host.h"
#include "bsp/input.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "tpk_audio.h"
#include "tpk_display.h"

void crispy_main(int argc, char** argv);
void crispy_sound_start(const char* tmpdir);

// The engine's errno (errno_tanmatsu.h).
int* crispy_errno(void) {
    return &errno;
}

static void fail(const char* f, ...) {
    va_list a;
    va_start(a, f);
    printf("HOSTTEST FAILED: ");
    vprintf(f, a);
    printf("\n");
    va_end(a);
    fflush(stdout);
    _exit(1);
}

// ---------------------------------------------------------------- the clock

static int64_t now_us = 1000;
static void    run_script(void);
static void    run_audio(void);

int64_t esp_timer_get_time(void) {
    return now_us += 2;
}

void vTaskDelay(TickType_t ms) {
    const int64_t end = now_us + (int64_t)ms * 1000;
    while (now_us < end) {
        now_us += end - now_us < 1000 ? end - now_us : 1000;
        run_audio();
        run_script();
    }
}

void vTaskDelete(TaskHandle_t t) {}

// ---------------------------------------------------------------- queues, and the input task

struct host_queue {
    unsigned        size, item, first, count;
    pthread_mutex_t lock;
    pthread_cond_t  change;
    bool            reader_waits;
    char            data[];
};

static pthread_t main_thread;

QueueHandle_t xQueueCreate(unsigned length, unsigned item) {
    struct host_queue* q = calloc(1, sizeof(*q) + length * item);
    q->size = length;
    q->item = item;
    pthread_mutex_init(&q->lock, NULL);
    pthread_cond_init(&q->change, NULL);
    return q;
}

BaseType_t xQueueSend(QueueHandle_t q, const void* item, TickType_t wait) {
    pthread_mutex_lock(&q->lock);
    const bool room = q->count < q->size;
    if (room) {
        memcpy(q->data + (q->first + q->count++) % q->size * q->item, item, q->item);
        pthread_cond_broadcast(&q->change);
    }
    pthread_mutex_unlock(&q->lock);
    return room;
}

BaseType_t xQueueReceive(QueueHandle_t q, void* item, TickType_t wait) {
    pthread_mutex_lock(&q->lock);
    while (q->count == 0 && wait != 0) {
        if (pthread_equal(pthread_self(), main_thread)) {
            // The game picker: only the script can bring a key.
            pthread_mutex_unlock(&q->lock);
            vTaskDelay(1);
            pthread_mutex_lock(&q->lock);
            continue;
        }
        q->reader_waits = true;
        pthread_cond_broadcast(&q->change);
        pthread_cond_wait(&q->change, &q->lock);
        q->reader_waits = q->count == 0;
    }
    const bool got = q->count > 0;
    if (got) {
        memcpy(item, q->data + q->first * q->item, q->item);
        q->first = (q->first + 1) % q->size;
        q->count--;
    }
    pthread_mutex_unlock(&q->lock);
    return got;
}

BaseType_t xQueueReset(QueueHandle_t q) {
    pthread_mutex_lock(&q->lock);
    q->count = 0;
    pthread_mutex_unlock(&q->lock);
    return pdTRUE;
}

static bool input_task;

static struct { void (*fn)(void*); void* arg; } input_start;
static void* input_thread(void* p) {
    input_start.fn(input_start.arg);
    return NULL;
}

BaseType_t xTaskCreatePinnedToCore(void (*fn)(void*), const char* name, uint32_t stack, void* arg, int prio,
                                   TaskHandle_t* out, int core) {
    if (strcmp(name, "doom-input") == 0) {
        input_start.fn  = fn;
        input_start.arg = arg;
        pthread_t t;
        pthread_create(&t, NULL, input_thread, NULL);
        input_task = true;
    } else {
        fn(arg);  // "usb-hid": it starts the host and ends
    }
    return pdPASS;
}

static QueueHandle_t bsp_queue;

esp_err_t bsp_input_get_queue(QueueHandle_t* out) {
    if (bsp_queue == NULL) {
        bsp_queue = xQueueCreate(32, sizeof(bsp_input_event_t));  // the BSP's size
    }
    *out = bsp_queue;
    return ESP_OK;
}

// As the BSP's, then waits until the input task has passed the event on.
esp_err_t bsp_input_inject_event(bsp_input_event_t* ev) {
    QueueHandle_t q;
    bsp_input_get_queue(&q);
    if (!xQueueSend(q, ev, 0)) {
        return ESP_FAIL;
    }
    pthread_mutex_lock(&q->lock);
    while (input_task && !(q->count == 0 && q->reader_waits)) {
        pthread_cond_wait(&q->change, &q->lock);
    }
    pthread_mutex_unlock(&q->lock);
    return ESP_OK;
}

// The badge's key names and events.
#include "../../main/key_script.c"

// ---------------------------------------------------------------- USB

static badge_hid_state_t hid;

esp_err_t badge_hid_init(QueueHandle_t q) {
    return ESP_OK;
}
esp_err_t badge_hid_deinit(void) {
    return ESP_OK;
}
void badge_hid_take_state(badge_hid_state_t* out, bool mouse, bool pad) {
    *out               = hid;
    hid.mouse_pressed  = 0;
    hid.mouse_released = 0;
}
void crispy_tanmatsu_leave_now(void) {
    printf("HOST: left at once\n");
    exit(3);
}

static void pad_plug(bool in) {
    memset(&hid.gamepad, 0, sizeof(hid.gamepad));
    hid.gamepad_seen  = in;
    hid.gamepad.valid = in;
    hid.gamepad.lx = hid.gamepad.ly = hid.gamepad.rx = hid.gamepad.ry = 128;
}

static void pad_button(const char* name, bool down) {
    gamepad_report_t* g = &hid.gamepad;
    if (!hid.gamepad_seen) {
        pad_plug(true);
    }
#define B(n, field) if (strcmp(name, n) == 0) { field = down; return; }
    B("a", g->buttons.a) B("b", g->buttons.b) B("x", g->buttons.x) B("y", g->buttons.y)
    B("l1", g->buttons.l1) B("r1", g->buttons.r1) B("l2", g->buttons.l2) B("r2", g->buttons.r2)
    B("l3", g->buttons.l3) B("r3", g->buttons.r3) B("start", g->buttons.start) B("back", g->buttons.select)
    B("up", g->dpad_up) B("down", g->dpad_down) B("left", g->dpad_left) B("right", g->dpad_right)
#undef B
    fail("no gamepad button %s", name);
}

static void mouse_button(int n, bool down) {
    hid.mouse_seen = true;
    if (down) {
        hid.mouse.buttons.val |= 1 << n;
        hid.mouse_pressed |= 1 << n;
    } else {
        hid.mouse.buttons.val &= ~(1 << n);
        hid.mouse_released |= 1 << n;
    }
}

// ---------------------------------------------------------------- memory

void* heap_caps_malloc(size_t size, unsigned caps) {
    return malloc(size);
}
void* heap_caps_aligned_alloc(size_t align, size_t size, unsigned caps) {
    void* p = NULL;
    return posix_memalign(&p, align, size) == 0 ? p : NULL;
}
void heap_caps_free(void* p) {
    free(p);
}
size_t heap_caps_get_free_size(unsigned caps) {
    return 0;
}

static size_t heap_used(void) {
    const struct mallinfo2 m = mallinfo2();
    return m.uordblks + m.hblkhd;
}

// ---------------------------------------------------------------- display

static size_t          pic_w, pic_h;
static const uint16_t* shown;
static unsigned        shown_count;

esp_err_t tpk_display_init(size_t w, size_t h) {
    pic_w = w;
    pic_h = h;
    return ESP_OK;
}
void      tpk_display_set_pixel_aspect(float a) {}
esp_err_t tpk_display_set_picture_size(size_t w, size_t h) {
    return tpk_display_init(w, h);
}
uint16_t* tpk_display_alloc_buffer(size_t w, size_t h) {
    return heap_caps_aligned_alloc(128, (w * h * 2 + 127) & ~127, 0);
}
void tpk_display_present(const uint16_t* p) {
    shown = p;
    shown_count++;
}
void tpk_display_present_async(const uint16_t* p) {
    tpk_display_present(p);
}
bool tpk_display_picture_busy(const uint16_t* p) {
    return p == shown;
}
bool tpk_display_present_wait_ms(uint32_t ms) {
    return true;
}

static void screenshot(const char* path) {
    FILE* f = fopen(path, "wb");
    if (f == NULL || shown == NULL) {
        fail("no picture for %s", path);
    }
    fprintf(f, "P6\n%d %d\n255\n", (int)pic_w, (int)pic_h);
    for (size_t i = 0; i < pic_w * pic_h; i++) {
        const uint16_t p = shown[i];
        fputc((p >> 11) << 3, f);
        fputc(((p >> 5) & 63) << 2, f);
        fputc((p & 31) << 3, f);
    }
    fclose(f);
}

// ---------------------------------------------------------------- sound

static tpk_audio_fill_cb_t fill;
static int                 volume = 50;
static int64_t             audio_next;
static int                 audio_peak;
static FILE*               audio_file;

esp_err_t tpk_audio_start(tpk_audio_fill_cb_t f) {
    fill = f;
    return ESP_OK;
}
void tpk_audio_stop(void) {
    fill = NULL;
}
void tpk_audio_set_volume(int v) {
    volume = v;
}
int tpk_audio_get_volume(void) {
    return volume;
}

static void run_audio(void) {
    static int16_t block[CONFIG_TPK_AUDIO_BLOCK_FRAMES * 2];
    static bool    busy;
    while (fill != NULL && !busy && now_us >= audio_next) {
        busy = true;
        fill(block, CONFIG_TPK_AUDIO_BLOCK_FRAMES);
        busy = false;
        for (int i = 0; i < CONFIG_TPK_AUDIO_BLOCK_FRAMES * 2; i++) {
            audio_peak = abs(block[i]) > audio_peak ? abs(block[i]) : audio_peak;
        }
        if (audio_file != NULL) {
            fwrite(block, 4, CONFIG_TPK_AUDIO_BLOCK_FRAMES, audio_file);
        }
        audio_next += (int64_t)CONFIG_TPK_AUDIO_BLOCK_FRAMES * 1000000 / CONFIG_TPK_AUDIO_SAMPLE_RATE;
        if (audio_next < now_us - 1000000) {
            audio_next = now_us;
        }
    }
}

// ---------------------------------------------------------------- the SD card

static const char* sd_dir;
static long        card_free = -1;  // bytes; -1: no limit
static long        cut_in    = -1;  // writes until the power goes; -1: never
static long        writes;

static const char* map_path(const char* path) {
    static char out[4][512];
    static int  n;
    if (strncmp(path, "/sd", 3) != 0) {
        return path;
    }
    n = (n + 1) % 4;
    snprintf(out[n], sizeof(out[n]), "%s%s", sd_dir, path + 3);
    return out[n];
}

// Every change to the card passes here first.
static void change(const char* what, const char* path) {
    writes++;
    if (cut_in > 0 && --cut_in == 0) {
        printf("HOST: the power goes at \"%s %s\"\n", what, path);
        fflush(stdout);
        _exit(77);
    }
}

static long size_of(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode) ? (long)st.st_size : 0;
}

static int limited_write(int fd, const char* data, size_t n) {
    change("write", "");
    if (card_free >= 0 && (long)n > card_free) {
        n = card_free;
        if (n == 0) {
            errno = ENOSPC;
            return -1;
        }
    }
    const int done = write(fd, data, n);
    if (card_free >= 0 && done > 0) {
        card_free -= done;
    }
    return done;
}

static ssize_t cookie_write(void* c, const char* data, size_t n) {
    size_t done = 0;
    while (done < n) {
        const int r = limited_write((int)(intptr_t)c, data + done, n - done);
        if (r <= 0) {
            return done;  // short: the stream reports an error
        }
        done += r;
    }
    return n;
}
static ssize_t cookie_read(void* c, char* data, size_t n) {
    return read((int)(intptr_t)c, data, n);
}
static int cookie_seek(void* c, off64_t* at, int whence) {
    const off_t r = lseek((int)(intptr_t)c, *at, whence);
    *at           = r;
    return r < 0 ? -1 : 0;
}
static int cookie_close(void* c) {
    return close((int)(intptr_t)c);
}

int host_open(const char* path, int flags, ...) {
    path = map_path(path);
    if (flags & O_CREAT) {
        change("create", path);
        const long old = flags & O_TRUNC ? size_of(path) : 0;
        if (card_free == 0) {
            errno = ENOSPC;
            return -1;
        }
        const int fd = open(path, flags, 0644);
        if (fd >= 0 && card_free >= 0) {
            card_free += old;
        }
        return fd;
    }
    return open(path, flags);
}

int host_write(int fd, const void* data, size_t n) {
    return limited_write(fd, data, n);
}

FILE* host_fopen(const char* path, const char* mode) {
    if (mode[0] == 'r') {
        return fopen(map_path(path), mode);
    }
    const int fd = host_open(path, (mode[0] == 'a' ? O_APPEND : O_TRUNC) | O_CREAT | O_RDWR);
    if (fd < 0) {
        return NULL;
    }
    cookie_io_functions_t io = {cookie_read, cookie_write, cookie_seek, cookie_close};
    return fopencookie((void*)(intptr_t)fd, mode, io);
}

DIR* host_opendir(const char* path) {
    return opendir(map_path(path));
}
int host_mkdir(const char* path, mode_t mode) {
    change("mkdir", path);
    return mkdir(map_path(path), mode);
}
int host_rmdir(const char* path) {
    change("rmdir", path);
    return rmdir(map_path(path));
}
int host_stat(const char* path, struct stat* st) {
    return stat(map_path(path), st);
}
int host_rename(const char* from, const char* to) {
    change("rename", from);
    to = map_path(to);
    if (access(to, F_OK) == 0) {
        errno = EEXIST;
        return -1;
    }
    return rename(map_path(from), to);
}
int host_remove(const char* path) {
    change("remove", path);
    path            = map_path(path);
    const long size = size_of(path);
    const int  r    = remove(path);
    if (r == 0 && card_free >= 0) {
        card_free += size;
    }
    return r;
}

// ---------------------------------------------------------------- the script

int  host_game_value(const char* name, bool* known);  // game_<engine>.c
bool host_game_command(const char* cmd, char* args);

static FILE*   script;
static int64_t script_at;
static char    line[256];
static bool    have_line;
static int     line_no;

// Releases that are due later: "key", "pad" and "click" hold for a time.
static struct {
    int64_t      at;
    int          kind;  // 0 free, 1 key, 2 gamepad, 3 mouse
    script_key_t key;
    char         name[16];
} later[16];

static void release_later(int ms, int kind, const script_key_t* key, const char* name) {
    for (int i = 0; i < 16; i++) {
        if (later[i].kind == 0) {
            later[i].at   = now_us + ms * 1000LL;
            later[i].kind = kind;
            if (key != NULL) {
                later[i].key = *key;
            }
            snprintf(later[i].name, sizeof(later[i].name), "%s", name);
            return;
        }
    }
    fail("too many keys held");
}

static void run_releases(void) {
    for (int i = 0; i < 16; i++) {
        if (later[i].kind != 0 && now_us >= later[i].at) {
            const int kind = later[i].kind;
            later[i].kind  = 0;
            if (kind == 1) {
                edge(&later[i].key, false);
            } else if (kind == 2) {
                pad_button(later[i].name, false);
            } else {
                mouse_button(atoi(later[i].name), false);
            }
        }
    }
}

static int value(const char* name) {
    if (strcmp(name, "volume") == 0) return volume;
    if (strcmp(name, "peak") == 0) { const int p = audio_peak; audio_peak = 0; return p; }
    if (strcmp(name, "heap_kb") == 0) return heap_used() / 1024;
    if (strcmp(name, "writes") == 0) return writes;
    if (strcmp(name, "card_free") == 0) return card_free;
    bool      known = false;
    const int v     = host_game_value(name, &known);
    if (!known) {
        fail("line %d: no value %s", line_no, name);
    }
    return v;
}

static void run(char* cmd) {
    char      word[16] = "", a[64] = "";
    int       n    = 0, x = 0, y = 0;
    sscanf(cmd, "%15s %n", word, &n);
    char* args = cmd + n;
    if (strcmp(word, "key") == 0 || strcmp(word, "down") == 0 || strcmp(word, "up") == 0) {
        int          hold = 80;
        script_key_t key;
        sscanf(args, "%63s %d", a, &hold);
        if (!find_key(a, &key)) {
            fail("line %d: no key %s", line_no, a);
        }
        key.name = "";
        edge(&key, word[0] != 'u');
        if (word[0] == 'k') {
            release_later(hold, 1, &key, a);
        }
    } else if (strcmp(word, "power") == 0) {
        power_edge(true);
        power_edge(false);
    } else if (strcmp(word, "pad") == 0) {
        int hold = 100;
        sscanf(args, "%15s %d", a, &hold);
        pad_button(a, true);
        release_later(hold, 2, NULL, a);
    } else if (strcmp(word, "paddown") == 0 || strcmp(word, "padup") == 0) {
        sscanf(args, "%15s", a);
        pad_button(a, word[3] == 'd');
    } else if (strcmp(word, "stick") == 0) {  // left x, left y, right x, right y: -100 to 100
        int v[4] = {0};
        sscanf(args, "%d %d %d %d", &v[0], &v[1], &v[2], &v[3]);
        pad_button("a", false);
        hid.gamepad.lx = 128 + v[0] * 127 / 100;
        hid.gamepad.ly = 128 + v[1] * 127 / 100;
        hid.gamepad.rx = 128 + v[2] * 127 / 100;
        hid.gamepad.ry = 128 + v[3] * 127 / 100;
    } else if (strcmp(word, "unplug") == 0) {
        pad_plug(false);
    } else if (strcmp(word, "mouse") == 0) {
        sscanf(args, "%d %d", &x, &y);
        hid.mouse_seen = true;
        hid.mouse_x += x;
        hid.mouse_y += y;
    } else if (strcmp(word, "wheel") == 0) {
        hid.mouse_seen = true;
        hid.mouse_scroll += atoi(args);
    } else if (strcmp(word, "click") == 0) {
        int hold = 100;
        sscanf(args, "%15s %d", a, &hold);
        mouse_button(atoi(a), true);
        release_later(hold, 3, NULL, a);
    } else if (strcmp(word, "shot") == 0) {
        screenshot(args);
    } else if (strcmp(word, "record") == 0) {  // raw 16-bit stereo, 44100 Hz
        audio_file = fopen(args, "wb");
    } else if (strcmp(word, "card") == 0) {  // bytes free from now on, -1: no limit
        card_free = atol(args);
    } else if (strcmp(word, "cut") == 0) {  // the power goes at the n-th write from now
        cut_in = atol(args);
    } else if (strcmp(word, "print") == 0) {
        char* save = NULL;
        printf("HOST %.1f s:", now_us / 1e6);
        for (char* t = strtok_r(args, " ", &save); t != NULL; t = strtok_r(NULL, " ", &save)) {
            if (t[strlen(t) - 1] == ':') {
                printf(" %s", t);  // a label
            } else {
                printf(" %s=%d", t, value(t));
            }
        }
        printf("\n");
    } else if (strcmp(word, "expect") == 0) {
        char op[3];
        if (sscanf(args, "%63s %2s %d", a, op, &x) != 3) {
            fail("line %d: expect NAME OP NUMBER", line_no);
        }
        const int  v  = value(a);
        const bool ok = strcmp(op, "==") == 0 ? v == x : strcmp(op, "!=") == 0 ? v != x : op[0] == '<' ? v < x : v > x;
        if (!ok) {
            if (shown != NULL) {
                char path[512];
                snprintf(path, sizeof(path), "%s-failed.ppm", sd_dir);
                screenshot(path);
            }
            fail("line %d: %s is %d, expected %s %d", line_no, a, v, op, x);
        }
        printf("HOST %.1f s: ok, %s is %d (%s %d)\n", now_us / 1e6, a, v, op, x);
    } else if (strcmp(word, "end") == 0) {
        printf("HOST: end of the script\n");
        fflush(stdout);
        _exit(0);
    } else if (!host_game_command(word, args)) {
        fail("line %d: no command %s", line_no, word);
    }
}

static void run_script(void) {
    static bool busy;
    if (busy) {
        return;
    }
    busy = true;
    run_releases();
    for (;;) {
        while (script != NULL && !have_line) {
            char text[256];
            int  wait = 0, n = 0;
            if (fgets(text, sizeof(text), script) == NULL) {
                fail("the script has no \"end\" and the game did not quit");
            }
            line_no++;
            text[strcspn(text, "\r\n")] = '\0';
            if (text[0] != '#' && sscanf(text, "%d %n", &wait, &n) == 1) {
                snprintf(line, sizeof(line), "%s", text + n);
                script_at = (script_at == 0 ? now_us : script_at) + wait * 1000LL;
                have_line = true;
            }
        }
        if (!have_line || now_us < script_at) {
            break;
        }
        // From here, not from the planned time: the game may have been busy.
        script_at = now_us;
        have_line = false;
        run(line);
    }
    busy = false;
}

static void at_exit(void) {
    printf("HOST: the game ended after %.1f s, %u pictures\n", now_us / 1e6, shown_count);
    fflush(stdout);
}

int host_pick(int argc, char** argv, int size);  // pick.c

int main(int argc, char** argv) {
    static char* args[48];
    int          n    = 0;
    bool         pick = false;
    main_thread       = pthread_self();
    setvbuf(stdout, NULL, _IOLBF, 0);
    args[n++] = "/sd/doom/crispy";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--sd") == 0 && i + 1 < argc) {
            sd_dir = argv[++i];
        } else if (strcmp(argv[i], "--script") == 0 && i + 1 < argc) {
            script = fopen(argv[++i], "r");
            if (script == NULL) {
                fail("no script %s", argv[i]);
            }
        } else if (strcmp(argv[i], "--pick") == 0) {
            pick = true;
        } else if (n < 40) {
            args[n++] = argv[i];
        }
    }
    if (sd_dir == NULL) {
        fail("--sd DIR is missing");
    }
    atexit(at_exit);
    if (pick) {
        n = host_pick(n, args, 48);
    }
    crispy_sound_start("/sd/doom");
    crispy_main(n, args);
    return 0;
}
