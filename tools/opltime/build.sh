#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Builds opltime-dosbox and opltime-nuked into $1 (default: this folder).
# -O2, as the badge build (CONFIG_COMPILER_OPTIMIZATION_PERF).
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-$here}
C=$here/../../components/crispy/crispy-doom
P=$here/../../components/crispy/port
D=$here/../../components/dbopl
inc="-I$P -I$P/sdl -I$C/src -I$C/opl -I$D/include"
common="$C/src/i_oplmusic.c $C/src/midifile.c $C/src/mus2mid.c $C/src/memio.c $C/opl/opl_queue.c $here/opltime.c"
cd "$out"
for emu in dosbox nuked; do
    def=""
    extra=""
    if [ $emu = nuked ]; then def=-DTANMATSU_OPL_NUKED; extra=$C/opl/opl3.c; fi
    objs=""
    for f in $common $extra $P/opl_tanmatsu.c; do
        o=$emu-$(basename "$f" .c).o
        gcc -O2 -w -DHAVE_CONFIG_H $def $inc -include string.h -include math.h -c "$f" -o "$o"
        objs="$objs $o"
    done
    gcc -O2 -w -iquote "$P/opl" $inc -c "$C/opl/opl.c" -o $emu-opl.o
    g++ -O2 -w -I"$D" -I"$D/include" -c "$D/dbopl_c.cpp" -o $emu-dbopl_c.o
    g++ -O2 -w -I"$D" -I"$D/include" -c "$D/dosbox/dbopl.cpp" -o $emu-dbopl.o
    g++ $objs $emu-opl.o $emu-dbopl_c.o $emu-dbopl.o -o opltime-$emu -lm
done
