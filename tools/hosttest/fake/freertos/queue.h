// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// PC stand-in for the badge header of this name (tools/hosttest/host.c).
#pragma once
#include "freertos/FreeRTOS.h"
QueueHandle_t xQueueCreate(unsigned length, unsigned item);
BaseType_t    xQueueSend(QueueHandle_t q, const void* item, TickType_t wait);
BaseType_t    xQueueReceive(QueueHandle_t q, void* item, TickType_t wait);
BaseType_t    xQueueReset(QueueHandle_t q);
