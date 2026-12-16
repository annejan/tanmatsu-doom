// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Debug builds only: presses the keys of a script on the card, for a test
// with nobody at the badge. A release build does nothing here.
void key_script_start(const char* path);
