# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
idf_component_register(
	SRCS "main.c" "game_picker.c" "key_script.c"
	PRIV_REQUIRES esp_app_format esp_timer fatfs nvs_flash badge-bsp
		tpk_badge_hid tpk_display tpk_sdlog tpk_crashlog tpk_audio crispy
	INCLUDE_DIRS ".")
# Only the engines call exit(): -u keeps the wrapper in the app for them
# (link_plugin.py wraps what the app has a __wrap_ symbol for).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=exit" "-Wl,-u,__wrap_exit")
