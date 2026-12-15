# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Crispy Doom (fabiangreffrath/crispy-doom), unchanged, built from
# candidates/crispy-doom. Its SDL platform files are left out and replaced by
# port/; port/sdl/ holds the few SDL names the engine files still use.
# GAME (doom, heretic or hexen) comes from the Makefile.
set(CRISPY ${CMAKE_CURRENT_LIST_DIR}/crispy-doom/src)
set(CRISPY_OPL ${CMAKE_CURRENT_LIST_DIR}/crispy-doom/opl)
if(NOT DEFINED GAME)
    set(GAME doom)
endif()

set(COMMON_FILES
    crispy i_system m_argv m_misc
    a11y aes_prng d_event d_iwad d_loop d_mode deh_str gusconf i_glob i_sound
    midifallback midifile mus2mid m_bbox m_cheat m_config m_controls m_fixed
    net_client net_common net_dedicated net_io net_loop net_packet net_petname net_query
    net_server net_structrw net_sdl p_mapformat p_rejectpad sha1 memio tables v_diskicon
    v_video v_trans w_checksum w_main w_wad w_file w_file_stdc w_merge z_zone i_truecolor)
set(DEH_FILES deh_io deh_main deh_mapping deh_text)

set(SRCS port/i_main_tanmatsu.c port/i_video_tanmatsu.c port/i_input_tanmatsu.c
         port/i_sound_tanmatsu.c port/i_timer_tanmatsu.c port/sdl_tanmatsu.c
         port/i_stubs_tanmatsu.c port/i_volume_tanmatsu.c)
# Sound: crispy's OPL music (i_oplmusic.c, opl/) on the port's OPL driver and
# the DOSBox OPL3 emulator (components/dbopl); effects in i_sound_tanmatsu.c.
list(APPEND SRCS port/opl_tanmatsu.c ${CRISPY}/i_oplmusic.c ${CRISPY_OPL}/opl.c ${CRISPY_OPL}/opl_queue.c)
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

idf_component_register(SRCS ${SRCS}
    INCLUDE_DIRS port port/sdl port/textscreen ${CRISPY} ${CRISPY}/${GAME} ${CRISPY_OPL}
    LDFRAGMENTS linker.lf
    PRIV_REQUIRES badge-bsp esp_timer esp_driver_ppa tpk_badge_hid tpk_display tpk_sdlog tpk_crashlog tpk_audio dbopl)
# opl.c lists its emulated driver only with SDL_mixer: port/opl/config.h turns
# that on for opl.c alone, and port/opl_tanmatsu.c is that driver.
set_source_files_properties(${CRISPY_OPL}/opl.c PROPERTIES COMPILE_OPTIONS "-iquote;${CMAKE_CURRENT_LIST_DIR}/port/opl")
string(TOUPPER ${GAME} GAME_UPPER)
target_compile_definitions(${COMPONENT_LIB} PRIVATE HAVE_CONFIG_H CRISPY_GAME_${GAME_UPPER} CRISPY_GAME_NAME="${GAME}")
# Upstream files that call SDL or string functions without the header.
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu11 -w "SHELL:-include string.h" "SHELL:-include ctype.h" "SHELL:-include math.h" "SHELL:-include SDL.h")
