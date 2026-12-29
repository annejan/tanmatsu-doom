# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The app's side of the engines: the engine area and the plugin loader
# (plugin/crispy_engine.c). The engines themselves are crispy_doom,
# crispy_heretic, crispy_hexen and crispy_strife (engine.cmake), linked into
# plugins by the main CMakeLists.txt.
idf_component_register(SRCS plugin/crispy_engine.c
    INCLUDE_DIRS plugin
    PRIV_REQUIRES esp_app_format esp_mm)
