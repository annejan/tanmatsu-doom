# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# One engine of Crispy Doom (fabiangreffrath/crispy-doom, a submodule,
# unchanged) with the port layer: components/crispy_doom, crispy_heretic,
# crispy_hexen and crispy_strife set GAME and include this file. Crispy's SDL
# platform files are left out and replaced by port/; port/sdl/ holds the few
# SDL names the engine files still use.
#
# The app does not link these libraries: nothing in it refers to them. Each
# is linked after the app, against the app's symbols, into an engine plugin
# (plugin/link_plugin.py, the main CMakeLists.txt) that the app loads from
# the SD card into its engine area (plugin/crispy_engine.c).
set(CRISPY_DIR ${CMAKE_CURRENT_LIST_DIR})
set(CRISPY ${CRISPY_DIR}/crispy-doom/src)
set(CRISPY_OPL ${CRISPY_DIR}/crispy-doom/opl)

set(COMMON_FILES
    crispy i_system m_argv m_misc
    a11y aes_prng d_event d_iwad d_loop d_mode deh_str gusconf i_glob i_sound
    midifallback midifile mus2mid m_bbox m_cheat m_config m_controls m_fixed
    net_client net_common net_dedicated net_io net_loop net_packet net_petname net_query
    net_server net_structrw net_sdl p_mapformat p_rejectpad sha1 memio tables v_diskicon
    v_video v_trans w_checksum w_main w_wad w_file w_file_stdc w_merge z_zone i_truecolor)
set(DEH_FILES deh_io deh_main deh_mapping deh_text)

set(PORT_FILES i_main_tanmatsu i_video_tanmatsu i_input_tanmatsu i_sound_tanmatsu i_timer_tanmatsu
    sdl_tanmatsu i_stubs_tanmatsu i_volume_tanmatsu opl_tanmatsu)
set(SRCS ${CRISPY_DIR}/plugin/plugin_head.c)
foreach(f ${PORT_FILES})
    list(APPEND SRCS ${CRISPY_DIR}/port/${f}.c)
endforeach()
# Sound: crispy's OPL music (i_oplmusic.c, opl/) on the port's OPL driver and
# the DOSBox OPL3 emulator (components/dbopl); effects in i_sound_tanmatsu.c.
list(APPEND SRCS ${CRISPY}/i_oplmusic.c ${CRISPY_OPL}/opl.c ${CRISPY_OPL}/opl_queue.c)
foreach(f ${COMMON_FILES})
    list(APPEND SRCS ${CRISPY}/${f}.c)
endforeach()
if(NOT GAME STREQUAL "hexen")
    foreach(f ${DEH_FILES})
        list(APPEND SRCS ${CRISPY}/${f}.c)
    endforeach()
endif()
file(GLOB GAME_SRCS ${CRISPY}/${GAME}/*.c)
list(APPEND SRCS ${GAME_SRCS})

# Strife: its save slots and its gamepad (port/strife/).
if(GAME STREQUAL "strife")
    list(APPEND SRCS ${CRISPY_DIR}/port/strife/strife_save.c ${CRISPY_DIR}/port/strife/strife_input.c)
endif()

idf_component_register(SRCS ${SRCS}
    PRIV_INCLUDE_DIRS ${CRISPY_DIR}/port ${CRISPY_DIR}/port/sdl ${CRISPY_DIR}/port/textscreen ${CRISPY_DIR}/plugin
        ${CRISPY} ${CRISPY}/${GAME} ${CRISPY_OPL}
    PRIV_REQUIRES badge-bsp esp_timer esp_driver_ppa tpk_badge_hid tpk_display tpk_sdlog tpk_crashlog tpk_audio dbopl)
# opl.c lists its emulated driver only with SDL_mixer: port/opl/config.h turns
# that on for opl.c alone, and port/opl_tanmatsu.c is that driver.
set_source_files_properties(${CRISPY_OPL}/opl.c PROPERTIES COMPILE_OPTIONS "-iquote;${CRISPY_DIR}/port/opl")
# Some calls of these four go to port/strife/ (strife_hooks.h).
if(GAME STREQUAL "strife")
    foreach(f d_main m_menu g_game m_saves)
        string(TOUPPER ${f} F_UPPER)
        set_source_files_properties(${CRISPY}/strife/${f}.c PROPERTIES COMPILE_OPTIONS
            "-DSTRIFE_HOOKS_${F_UPPER};-include;${CRISPY_DIR}/port/strife/strife_hooks.h")
    endforeach()
endif()
string(TOUPPER ${GAME} GAME_UPPER)
target_compile_definitions(${COMPONENT_LIB} PRIVATE HAVE_CONFIG_H CRISPY_GAME_${GAME_UPPER} CRISPY_GAME_NAME="${GAME}")
# Upstream files that call SDL or string functions without the header.
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu11 -w "SHELL:-include ${CRISPY_DIR}/port/errno_tanmatsu.h" "SHELL:-include string.h" "SHELL:-include ctype.h" "SHELL:-include math.h" "SHELL:-include SDL.h")
