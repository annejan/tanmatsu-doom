// SPDX-FileCopyrightText: 2005-2014 Simon Howard
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// OPL driver for the Tanmatsu, after crispy's opl/opl_sdl.c: the same timer
// emulation, the same callback queue run by the sound output, but the output
// is a call from the audio task (opl_tanmatsu_render()) instead of an SDL_mixer
// effect. See opl_tanmatsu.h.
//
// It takes the name opl_sdl_driver: crispy's opl/opl.c lists that driver only,
// and only when SDL_mixer is on (port/opl/config.h turns that on for opl.c).
//
// Threads: the game task calls the opl_* driver functions (song start, stop,
// volume, pause) and, through i_oplmusic.c, writes registers. The audio task
// renders, moves the time and runs the song's callbacks, which write registers
// too. Only the audio task touches the emulated chip: register writes go
// through a queue that render() empties before each piece it generates, in the
// order they were made. `state` guards the queue, the callback queue and the
// time. `callback_lock` is OPL_Lock(): the game holds it while it changes the
// song (and while i_oplmusic.c writes and reads the song's temporary file); the
// audio task only tries to take it, and when it cannot, it plays on and runs
// the callbacks one block later, instead of letting the sound run dry.
//
// The emulator: TANMATSU_OPL_NUKED picks crispy's Nuked OPL3 (opl/opl3.c,
// always 49716 Hz inside, resampled); the default is the DOSBox OPL3 of
// components/dbopl, which runs at the output rate. NOTES.md, "Sound", has the
// measurements.
//
// This file also builds on the PC for the measurement in tools/opltime/: no
// ESP_PLATFORM means one thread, no locks, and a wait renders.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "opl.h"
#include "opl_internal.h"
#include "opl_queue.h"
#include "opl_tanmatsu.h"
#include "opl/sdl_opl.h"

#ifdef TANMATSU_OPL_NUKED
#include "opl3.h"
#else
#include "dbopl_c.h"
#endif

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#define RENDER_ATTR IRAM_ATTR
#else
#define RENDER_ATTR
#endif

// ---------------------------------------------------------------- locks

#ifdef ESP_PLATFORM
static SemaphoreHandle_t state_lock;     // queue, callbacks, time
static SemaphoreHandle_t callback_lock;  // OPL_Lock()
static TaskHandle_t      render_task;

static void state_take(void) {
    xSemaphoreTake(state_lock, portMAX_DELAY);
}
static void state_give(void) {
    xSemaphoreGive(state_lock);
}
static void make_locks(void) {
    if (state_lock == NULL) {
        state_lock    = xSemaphoreCreateMutex();
        callback_lock = xSemaphoreCreateRecursiveMutex();
    }
}
static int callback_try(void) {
    return xSemaphoreTakeRecursive(callback_lock, 0) == pdTRUE;
}
static void callback_take(void) {
    xSemaphoreTakeRecursive(callback_lock, portMAX_DELAY);
}
static void callback_give(void) {
    xSemaphoreGiveRecursive(callback_lock);
}
static int on_render_task(void) {
    return xTaskGetCurrentTaskHandle() == render_task;
}
static void wait_a_tick(void) {
    vTaskDelay(1);
}
static void* alloc_internal(size_t size) {
    void* p = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return p != NULL ? p : heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
}
#else
static void state_take(void) {}
static void state_give(void) {}
static void make_locks(void) {}
static int  callback_try(void) {
    return 1;
}
static void callback_take(void) {}
static void callback_give(void) {}
static int  on_render_task(void) {
    return 1;
}
static void wait_a_tick(void) {
    static int16_t scratch[64 * 2];
    opl_tanmatsu_render(scratch, 64);
}
static void* alloc_internal(size_t size) {
    return malloc(size);
}
#endif

// ---------------------------------------------------------------- emulator

#ifdef TANMATSU_OPL_NUKED
static opl3_chip* chip;
static int emu_new(unsigned rate) {
    chip = alloc_internal(sizeof(*chip));
    if (chip == NULL) {
        return 0;
    }
    OPL3_Reset(chip, rate);
    return 1;
}
static void emu_free(void) {
    free(chip);
    chip = NULL;
}
static RENDER_ATTR void emu_write(unsigned reg, unsigned val) {
    OPL3_WriteRegBuffered(chip, (uint16_t)reg, (uint8_t)val);
}
static RENDER_ATTR void emu_generate(int16_t* out, unsigned frames) {
    OPL3_GenerateStream(chip, out, frames);
}
const char* opl_tanmatsu_emulator(void) {
    return "Nuked OPL3 (crispy opl3.c)";
}
#else
static dbopl_t* chip;
static int emu_new(unsigned rate) {
    chip = dbopl_new(rate);
    return chip != NULL;
}
static void emu_free(void) {
    dbopl_free(chip);
    chip = NULL;
}
static RENDER_ATTR void emu_write(unsigned reg, unsigned val) {
    dbopl_write(chip, reg, val);
}
static RENDER_ATTR void emu_generate(int16_t* out, unsigned frames) {
    dbopl_generate(chip, out, frames);
}
const char* opl_tanmatsu_emulator(void) {
    return "DOSBox OPL3 (dbopl)";
}
#endif

// ---------------------------------------------------------------- state

typedef struct {
    unsigned int rate;         // Number of times the timer is advanced per sec.
    unsigned int enabled;      // Non-zero if timer is enabled.
    unsigned int value;        // Last value that was set.
    uint64_t     expire_time;  // Calculated time that timer will expire.
} opl_timer_t;

static opl_timer_t timer1 = {12500, 0, 0, 0};
static opl_timer_t timer2 = {3125, 0, 0, 0};

static unsigned              rate = 22050;
static volatile int          ready;
static volatile int          started;
static volatile int          rendering;
static opl_callback_queue_t* callback_queue;
static uint64_t              total_frames;  // rendered since start
static uint64_t              current_time;  // us, total_frames at `rate`
static uint64_t              pause_offset;
static int                   paused;
static int                   callbacks_late;  // callback_lock was busy
static unsigned              register_num;

// Register writes on their way to the chip: (reg << 8) | value.
#define WRITE_QUEUE 1024
static uint32_t write_queue[WRITE_QUEUE];
static unsigned write_head, write_tail;  // under `state`

void opl_tanmatsu_set_rate(unsigned r) {
    rate = r;
}
unsigned opl_tanmatsu_rate(void) {
    return rate;
}
void opl_tanmatsu_set_ready(int r) {
    ready = r;
}

// Under `state`, on the audio task.
static RENDER_ATTR void drain_writes(void) {
    while (write_tail != write_head) {
        const uint32_t w = write_queue[write_tail % WRITE_QUEUE];
        emu_write(w >> 8, w & 0xff);
        write_tail++;
    }
}

static void queue_write(unsigned reg, unsigned value) {
    for (;;) {
        if (!started) {
            return;  // nothing renders any more: the write would wait forever
        }
        state_take();
        if (write_head - write_tail < WRITE_QUEUE) {
            write_queue[write_head % WRITE_QUEUE] = (reg << 8) | (value & 0xff);
            write_head++;
            state_give();
            return;
        }
        if (on_render_task()) {
            // Full, and we are the one that empties it.
            drain_writes();
            state_give();
            continue;
        }
        state_give();
        wait_a_tick();
    }
}

// ---------------------------------------------------------------- render

// Moves the time by `frames` and runs the callbacks that are due.
static RENDER_ATTR void advance_time(unsigned frames) {
    opl_callback_t callback;
    void*          data;

    state_take();
    total_frames += frames;
    const uint64_t now = total_frames * OPL_SECOND / rate;
    if (paused) {
        pause_offset += now - current_time;
    }
    current_time = now;
    int due = !OPL_Queue_IsEmpty(callback_queue) && current_time >= OPL_Queue_Peek(callback_queue) + pause_offset;
    state_give();
    if (!due) {
        return;
    }
    if (!callback_try()) {
        callbacks_late = 1;
        return;
    }
    for (;;) {
        state_take();
        due = !OPL_Queue_IsEmpty(callback_queue) && current_time >= OPL_Queue_Peek(callback_queue) + pause_offset &&
              OPL_Queue_Pop(callback_queue, &callback, &data);
        state_give();
        if (!due) {
            break;
        }
        callback(data);
    }
    callback_give();
}

int RENDER_ATTR opl_tanmatsu_render(int16_t* out, unsigned frames) {
    // Busy first, then the check: Tanmatsu_Shutdown() clears `started` and
    // then waits for `rendering` to drop before it frees the chip.
    rendering = 1;
    __sync_synchronize();
    if (!started) {
        rendering = 0;
        return 0;
    }
#ifdef ESP_PLATFORM
    render_task = xTaskGetCurrentTaskHandle();
#endif
    unsigned filled = 0;
    callbacks_late  = 0;
    while (filled < frames && started) {
        unsigned n = frames - filled;
        state_take();
        drain_writes();
        // Generate up to the next callback, so that its register writes land
        // on the sample they are meant for (opl_sdl.c does the same).
        if (!paused && !callbacks_late && !OPL_Queue_IsEmpty(callback_queue)) {
            const uint64_t next = OPL_Queue_Peek(callback_queue) + pause_offset;
            if (next <= current_time) {
                n = 0;
            } else {
                const uint64_t need = ((next - current_time) * rate + OPL_SECOND - 1) / OPL_SECOND;
                if (need < n) {
                    n = (unsigned)need;
                }
            }
        }
        state_give();
        if (n > 0) {
            emu_generate(out + filled * 2, n);
            filled += n;
        }
        advance_time(n);
    }
    rendering = 0;
    return 1;
}

// ---------------------------------------------------------------- driver

static void Tanmatsu_Shutdown(void) {
    if (!started) {
        return;
    }
    started = 0;
    __sync_synchronize();
    while (rendering) {
        wait_a_tick();
    }
    OPL_Queue_Destroy(callback_queue);
    callback_queue = NULL;
    emu_free();
}

static int Tanmatsu_Init(unsigned int port_base) {
    (void)port_base;
    if (!ready) {
        printf("OPL_Tanmatsu: the audio output is not running\n");
        return 0;
    }
    make_locks();
    callback_queue = OPL_Queue_Create();
    if (callback_queue == NULL || !emu_new(rate)) {
        printf("OPL_Tanmatsu: out of memory\n");
        return 0;
    }
    total_frames = current_time = pause_offset = 0;
    paused       = 0;
    write_head = write_tail = 0;
    timer1.enabled = timer2.enabled = 0;
    printf("OPL_Tanmatsu: %s at %u Hz\n", opl_tanmatsu_emulator(), rate);
    started = 1;
    return 1;
}

static unsigned int Tanmatsu_PortRead(opl_port_t port) {
    unsigned int result = 0;

    if (port == OPL_REGISTER_PORT_OPL3) {
        return 0xff;
    }
    if (!timer1.enabled && !timer2.enabled) {
        return 0;
    }
    state_take();
    if (timer1.enabled && current_time > timer1.expire_time) {
        result |= 0x80;  // Either have expired
        result |= 0x40;  // Timer 1 has expired
    }
    if (timer2.enabled && current_time > timer2.expire_time) {
        result |= 0x80;  // Either have expired
        result |= 0x20;  // Timer 2 has expired
    }
    state_give();
    return result;
}

static void TimerEnd(opl_timer_t* timer) {
    // If the timer is enabled, calculate the time when it will expire.
    if (timer->enabled) {
        const int tics = 0x100 - timer->value;
        state_take();
        timer->expire_time = current_time + ((uint64_t)tics * OPL_SECOND) / timer->rate;
        state_give();
    }
}

static void WriteRegister(unsigned int reg_num, unsigned int value) {
    switch (reg_num) {
        case OPL_REG_TIMER1:
            timer1.value = value;
            TimerEnd(&timer1);
            break;

        case OPL_REG_TIMER2:
            timer2.value = value;
            TimerEnd(&timer2);
            break;

        case OPL_REG_TIMER_CTRL:
            if (value & 0x80) {
                timer1.enabled = 0;
                timer2.enabled = 0;
            } else {
                if ((value & 0x40) == 0) {
                    timer1.enabled = (value & 0x01) != 0;
                    TimerEnd(&timer1);
                }
                if ((value & 0x20) == 0) {
                    timer2.enabled = (value & 0x02) != 0;
                    TimerEnd(&timer2);
                }
            }
            break;

        default:
            queue_write(reg_num, value);
            break;
    }
}

static void Tanmatsu_PortWrite(opl_port_t port, unsigned int value) {
    if (port == OPL_REGISTER_PORT) {
        register_num = value;
    } else if (port == OPL_REGISTER_PORT_OPL3) {
        register_num = value | 0x100;
    } else if (port == OPL_DATA_PORT) {
        WriteRegister(register_num, value);
    }
}

// After Tanmatsu_Shutdown the queue is gone: calls that come later do nothing.
static void Tanmatsu_SetCallback(uint64_t us, opl_callback_t callback, void* data) {
    state_take();
    if (callback_queue != NULL) {
        OPL_Queue_Push(callback_queue, callback, data, current_time - pause_offset + us);
    }
    state_give();
}

static void Tanmatsu_ClearCallbacks(void) {
    state_take();
    if (callback_queue != NULL) {
        OPL_Queue_Clear(callback_queue);
    }
    state_give();
}

static void Tanmatsu_Lock(void) {
    callback_take();
}

static void Tanmatsu_Unlock(void) {
    callback_give();
}

static void Tanmatsu_SetPaused(int p) {
    state_take();
    paused = p;
    state_give();
}

static void Tanmatsu_AdjustCallbacks(float factor) {
    state_take();
    if (callback_queue != NULL) {
        OPL_Queue_AdjustCallbacks(callback_queue, current_time, factor);
    }
    state_give();
}

opl_driver_t opl_sdl_driver = {
    "Tanmatsu",
    Tanmatsu_Init,
    Tanmatsu_Shutdown,
    Tanmatsu_PortRead,
    Tanmatsu_PortWrite,
    Tanmatsu_SetCallback,
    Tanmatsu_ClearCallbacks,
    Tanmatsu_Lock,
    Tanmatsu_Unlock,
    Tanmatsu_SetPaused,
    Tanmatsu_AdjustCallbacks,
};

// ---------------------------------------------------------------- SDL names
// opl.c's OPL_Delay() waits on an SDL mutex and condition until a callback
// fires; OPL_Detect() calls it once at start. The callback sets a flag that
// OPL_Delay() reads after each wait, so a wait of one tick is enough.

static int sdl_dummy;

SDL_mutex* SDL_CreateMutex(void) {
    return (SDL_mutex*)&sdl_dummy;
}
void SDL_DestroyMutex(SDL_mutex* m) {
    (void)m;
}
int SDL_LockMutex(SDL_mutex* m) {
    (void)m;
    return 0;
}
int SDL_UnlockMutex(SDL_mutex* m) {
    (void)m;
    return 0;
}
SDL_cond* SDL_CreateCond(void) {
    return (SDL_cond*)&sdl_dummy;
}
void SDL_DestroyCond(SDL_cond* c) {
    (void)c;
}
int SDL_CondSignal(SDL_cond* c) {
    (void)c;
    return 0;
}
int SDL_CondWait(SDL_cond* c, SDL_mutex* m) {
    (void)c;
    (void)m;
    wait_a_tick();
    return 0;
}
