#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Builds the PC test of one engine (host.c) into a folder:
#     tools/hosttest/build.sh strife OUT [plain]
# 32 bits, as the badge, with the address and undefined-behaviour sanitizers
# ("plain": without them, for memory numbers).
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$here/../..
game=$1
out=$2
mode=${3:-asan}
[ -n "$out" ] || { echo "usage: build.sh ENGINE OUT [plain]"; exit 2; }
mkdir -p "$out"
E=$root/components/crispy
C=$E/crispy-doom
K=$root/port-kit/components
D=$root/components/dbopl
flags="-m32 -g -O1 -w -std=gnu11 -fno-strict-aliasing -D_GNU_SOURCE -DHAVE_CONFIG_H -DHOST_ENGINE=\"$game\" -DCRISPY_GAME_NAME=\"$game\" -DCRISPY_GAME_${game^^}"
san=""
[ "$mode" = plain ] || san="-fsanitize=address,undefined -fno-sanitize=alignment,shift -fno-omit-frame-pointer"
inc="-I$here -I$here/fake -I$E/port -I$E/port/sdl -I$E/port/textscreen -I$E/plugin -I$C/src -I$C/src/$game -I$C/opl"
inc="$inc -I$D/include -I$K/tpk_display/include -I$K/tpk_audio/include -I$K/tpk_sdlog/include -I$K/tpk_crashlog/include"
inc="$inc -I$K/tpk_badge_hid/include -I$root/main -I$root/managed_components/badgeteam__badge-bsp"
inc="$inc -I$root/managed_components/badgeteam__hid-host/include"
pre="-include $here/host_fs.h -include $E/port/errno_tanmatsu.h -include string.h -include ctype.h -include math.h -include SDL.h"

# The file lists of the badge build.
srcs=""
for f in $(sed -n '/^set(PORT_FILES/,/)/p' "$E/engine.cmake" | sed 's/set(PORT_FILES//; s/)//'); do srcs="$srcs $E/port/$f.c"; done
for f in $(sed -n '/^set(COMMON_FILES/,/)/p' "$E/engine.cmake" | sed 's/set(COMMON_FILES//; s/)//'); do srcs="$srcs $C/src/$f.c"; done
[ "$game" = hexen ] || for f in deh_io deh_main deh_mapping deh_text; do srcs="$srcs $C/src/$f.c"; done
srcs="$srcs $C/src/i_oplmusic.c $C/opl/opl_queue.c $C/opl/opl.c"
for f in "$C/src/$game"/*.c; do srcs="$srcs $f"; done
[ "$game" != strife ] || srcs="$srcs $E/port/strife/strife_save.c $E/port/strife/strife_input.c"
srcs="$srcs $here/host.c $here/pick.c $here/game_$game.c"

{
    echo "all: $out/hosttest"
    objs=""
    for s in $srcs; do
        n=$(echo "${s#"$root"/}" | tr '/' '_')
        o=$out/${n%.c}.o
        extra="$pre"
        case "$s" in
            */opl/opl.c) extra="-iquote $E/port/opl $pre" ;;
            */hosttest/host.c) extra="" ;;
            */strife/d_main.c | */strife/m_menu.c | */strife/g_game.c | */strife/m_saves.c)
                b=$(basename "$s" .c)
                extra="$pre -DSTRIFE_HOOKS_${b^^} -include $E/port/strife/strife_hooks.h" ;;
        esac
        echo "$o: $s"
        echo "	gcc $(printf '%s' "$flags" | sed 's/"/\\"/g') $san $inc $extra -c $s -o $o"
        objs="$objs $o"
    done
    for s in dbopl_c dosbox/dbopl; do
        o=$out/cpp_$(basename $s).o
        echo "$o: $D/$s.cpp"
        echo "	g++ -m32 -g -O2 -w -I$D -I$D/include -c $D/$s.cpp -o $o"
        objs="$objs $o"
    done
    echo "$out/hosttest: $objs"
    echo "	g++ -m32 $san $objs -o $out/hosttest -lm -lpthread"
} > "$out/Makefile"
make -f "$out/Makefile" -j2 all
