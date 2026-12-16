/*
 * SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * An engine plugin: one image, linked to run at the address of the app's
 * engine area (crispy_engine_area in crispy_engine.c). The link
 * (link_plugin.py) gives that address as __plugin_area and its end as
 * __plugin_area_end, and the app's own symbols with --just-symbols: a call
 * from the engine into the app (libc, FreeRTOS, the BSP, the port kit) goes
 * straight to the app's code. Code, data and .bss are one block, in the
 * order the head describes. From tanmatsu-scummvm's plugin.ld.
 */

EXTERN(crispy_engine_head)

SECTIONS
{
    . = __plugin_area;

    .text : {
        KEEP(*(.crispy_engine_head))
        *(.text.unlikely .text.unlikely.*)
        *(.text .text.* .gnu.linkonce.t.*)
        *(.iram1 .iram1.*)
    }

    .rodata : ALIGN(16) {
        *(.rodata .rodata.* .gnu.linkonce.r.*)
        *(.srodata .srodata.*)
        *(.flash.rodata .flash.rodata.*)
    }

    .init_array : ALIGN(4) {
        __plugin_ctors = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
        KEEP(*(.init_array .ctors))
        __plugin_ctors_end = .;
    }

    .data : ALIGN(16) {
        *(.data .data.* .gnu.linkonce.d.*)
        *(.sdata .sdata.* .sdata2 .sdata2.* .gnu.linkonce.s.*)
        *(.dram1 .dram1.*)
        . = ALIGN(16);
        __plugin_file_end = .;
    }

    .bss (NOLOAD) : ALIGN(16) {
        *(.sbss .sbss.* .gnu.linkonce.sb.*)
        *(.bss .bss.* .gnu.linkonce.b.*)
        *(.ext_ram.bss .ext_ram.bss.*)
        *(COMMON)
        . = ALIGN(16);
    }
    __plugin_end = .;

    ASSERT(__plugin_end <= __plugin_area_end, "The engine does not fit in the engine area: make CRISPY_ENGINE_AREA_KB bigger")

    /DISCARD/ : {
        *(.eh_frame .eh_frame_hdr .gcc_except_table .gcc_except_table.*)
        *(.comment .note .note.*)
    }
}
