// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// PC stand-in for the badge header of this name (tools/hosttest/host.c).
#pragma once
#include <stddef.h>
#define MALLOC_CAP_SPIRAM   1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT     4
#define MALLOC_CAP_DMA      8
void*  heap_caps_malloc(size_t size, unsigned caps);
void*  heap_caps_aligned_alloc(size_t align, size_t size, unsigned caps);
void   heap_caps_free(void* p);
size_t heap_caps_get_free_size(unsigned caps);
