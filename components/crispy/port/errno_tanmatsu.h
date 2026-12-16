// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Included before every engine file (engine.cmake). picolibc's errno is a
// thread-local variable of the app; an engine plugin is linked against the
// app's symbols (plugin/link_plugin.py), which cannot give it a TLS symbol.
// So the engine reads and writes errno through the app's crispy_errno()
// (plugin/crispy_engine.c), which returns the calling task's errno.

#pragma once

#include <errno.h>

int* crispy_errno(void);
#undef errno
#define errno (*crispy_errno())
