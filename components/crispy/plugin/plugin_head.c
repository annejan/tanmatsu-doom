// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The head of every engine plugin (crispy_engine.h). plugin.ld puts it
// first; link_plugin.py fills in the app's SHA-256 and the name.

#include "crispy_engine.h"

extern char __plugin_area[];
extern char __plugin_file_end[];
extern char __plugin_end[];
extern const crispy_engine_func_t __plugin_ctors[];
extern const crispy_engine_func_t __plugin_ctors_end[];

void crispy_main(int argc, char** argv);
void crispy_sound_start(const char* tmpdir);
void crispy_sound_stop(void);
void I_TanmatsuStopInput(void);
void I_TanmatsuRequestQuit(void);
extern volatile uint32_t crispy_frames;
extern volatile int64_t  crispy_convert_us;

__attribute__((section(".crispy_engine_head"), used)) const crispy_engine_head_t crispy_engine_head = {
    .magic          = CRISPY_ENGINE_MAGIC,
    .head_version   = CRISPY_ENGINE_HEAD_VERSION,
    .app_elf_sha256 = CRISPY_ENGINE_SHA_PLACEHOLDER,
    .name           = "",
    .link_address   = (uint32_t)__plugin_area,
    .file_end       = (uint32_t)__plugin_file_end,
    .end            = (uint32_t)__plugin_end,
    .ctors          = __plugin_ctors,
    .ctors_end      = __plugin_ctors_end,
    .main           = crispy_main,
    .sound_start    = crispy_sound_start,
    .sound_stop     = crispy_sound_stop,
    .stop_input     = I_TanmatsuStopInput,
    .request_quit   = I_TanmatsuRequestQuit,
    .frames         = &crispy_frames,
    .convert_us     = &crispy_convert_us,
};
