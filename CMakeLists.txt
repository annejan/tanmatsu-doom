# SPDX-FileCopyrightText: 2024 Nicolai Electronics
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
cmake_minimum_required(VERSION 3.10)
# The port kit's components. A port that pins the kit as a submodule at
# port-kit/ writes ${CMAKE_CURRENT_LIST_DIR}/port-kit/components here.
set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/port-kit/components)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(application)

# The engines (components/crispy_doom, crispy_heretic, crispy_hexen,
# crispy_strife) are not part of the app: each is linked after it, against its symbols, into
# build/<...>/engines/<engine>.plg (components/crispy/plugin). The app keeps
# every function an engine calls (plugin_externs.rsp), so it is linked after
# the engines' libraries are compiled.
set(engines doom heretic hexen strife)
idf_build_get_property(exe EXECUTABLE)
idf_build_get_property(python PYTHON)
set(plugin_dir ${CMAKE_CURRENT_LIST_DIR}/components/crispy/plugin)
get_filename_component(tool_dir ${CMAKE_C_COMPILER} DIRECTORY)
set(nm ${tool_dir}/riscv32-esp-elf-nm)
set(engine_libs "")
set(engine_targets "")
foreach(engine ${engines})
    list(APPEND engine_libs $<TARGET_FILE:idf::crispy_${engine}>)
    list(APPEND engine_targets idf::crispy_${engine})
endforeach()
set(externs ${CMAKE_BINARY_DIR}/plugin_externs.rsp)
add_custom_command(OUTPUT ${externs}
    COMMAND ${python} ${plugin_dir}/plugin_externs.py --nm ${nm} --out ${externs} ${engine_libs}
    DEPENDS ${plugin_dir}/plugin_externs.py ${engine_targets}
    COMMENT "Listing what the engines use from the app"
    VERBATIM)
add_custom_target(crispy_plugin_externs DEPENDS ${externs})
add_dependencies(${exe} crispy_plugin_externs)
set_property(TARGET ${exe} APPEND PROPERTY LINK_DEPENDS ${externs})
target_link_options(${exe} PRIVATE "-Wl,@${externs}")

set(engine_files "")
foreach(engine ${engines})
    set(out ${CMAKE_BINARY_DIR}/engines/${engine}.plg)
    add_custom_command(OUTPUT ${out}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/engines
        COMMAND ${python} ${plugin_dir}/link_plugin.py --name ${engine} --app $<TARGET_FILE:${exe}>
            --lib $<TARGET_FILE:idf::crispy_${engine}> --lds ${plugin_dir}/plugin.ld --out ${out}
            --cc ${CMAKE_C_COMPILER} --nm ${nm} --objcopy ${tool_dir}/riscv32-esp-elf-objcopy
        DEPENDS ${exe} idf::crispy_${engine} ${plugin_dir}/link_plugin.py ${plugin_dir}/plugin.ld
        COMMENT "Linking the engine plugin ${engine}"
        VERBATIM)
    list(APPEND engine_files ${out})
endforeach()
add_custom_target(crispy_engines ALL DEPENDS ${engine_files})
