# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
# doomgeneric (ozkl/doomgeneric), unchanged, plus the badge's DG_* functions.
set(DG ${CMAKE_CURRENT_LIST_DIR}/../../../../candidates/doomgeneric/doomgeneric)
set(DG_FILES dummy am_map doomdef doomstat dstrings d_event d_items d_iwad d_loop d_main d_mode d_net
    f_finale f_wipe g_game hu_lib hu_stuff info i_cdmus i_endoom i_joystick i_scale i_sound i_system
    i_timer memio m_argv m_bbox m_cheat m_config m_controls m_fixed m_menu m_misc m_random p_ceilng
    p_doors p_enemy p_floor p_inter p_lights p_map p_maputl p_mobj p_plats p_pspr p_saveg p_setup
    p_sight p_spec p_switch p_telept p_tick p_user r_bsp r_data r_draw r_main r_plane r_segs r_sky
    r_things sha1 sounds statdump st_lib st_stuff s_sound tables v_video wi_stuff w_checksum w_file
    w_main w_wad z_zone w_file_stdc i_input i_video doomgeneric)
set(SRCS port/dg_tanmatsu.c)
foreach(f ${DG_FILES})
    list(APPEND SRCS ${DG}/${f}.c)
endforeach()
idf_component_register(SRCS ${SRCS}
    INCLUDE_DIRS ${DG} port
    PRIV_REQUIRES badge-bsp esp_timer tpk_display tpk_badge_hid tpk_sdlog
    LDFRAGMENTS linker.lf)
target_compile_definitions(${COMPONENT_LIB} PRIVATE CMAP256 DOOMGENERIC_RESX=320 DOOMGENERIC_RESY=200 NORMALUNIX LINUX)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu11 -w)
