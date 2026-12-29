#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Runs the Strife tests on the PC:
#     tools/hosttest/test-strife.sh BUILD GAMEDIR WORK [name...]
# BUILD: the folder of build.sh strife; GAMEDIR: strife1.wad and voices.wad;
# WORK: a folder for the runs (SD cards, logs, pictures).
set -u
here=$(cd "$(dirname "$0")" && pwd)
bin=${1:?BUILD}/hosttest
data=$(cd "${2:?GAMEDIR}" && pwd)
work=${3:?WORK}
shift 3
want=${*:-keys load pad mouse death full loadfull hubfull cut}
mkdir -p "$work/shots"
export ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1
failed=0

card() { # an empty card with the game
    rm -rf "${work:?}/${1:?}"
    mkdir -p "$work/$1/strife" "$work/$1/doom"
    ln -s "$data/strife1.wad" "$data/voices.wad" "$work/$1/strife/"
}
copy() { # the card of one test as the start of another
    rm -rf "${work:?}/${2:?}"
    cp -a "$work/$1" "$work/$2"
}
# run CARD SCRIPT LOG: 0 when the script reached its end or the game quit
run() {
    sed "s|SHOTS|$work/shots|" "$2" > "$work/$3.script"
    timeout 300 "$bin" --sd "$work/$1" --script "$work/$3.script" --pick > "$work/$3.log" 2>&1
}
result() { # NAME STATUS
    if [ "$2" = 0 ]; then echo "ok      $1"; else echo "FAILED  $1"; failed=1; fi
}
simple() { # NAME CARD
    run "$2" "$here/strife/$1.txt" "$1"
    local r=$?
    grep -E "HOSTTEST FAILED|ERROR: AddressSanitizer|I_Error" "$work/$1.log"
    result "$1" $r
}
has_saves() {
    [ -s "$work/keys/strife/strife1/strfsav1.ssg/current" ] || { echo "run the test keys first"; exit 2; }
}
which_map() { sed -n 's/.*check: map=\([0-9]*\).*/\1/p' "$1"; }

for t in $want; do
    case $t in
        keys | pad | mouse | death)
            card "$t"
            simple "$t" "$t"
            if [ "$t" = keys ] || [ "$t" = pad ]; then
                grep -q "the game ended" "$work/$t.log" || result "$t: it quits" 1
                [ -s "$work/$t/strife/strife1/strife.cfg" ] || result "$t: a configuration is written" 1
            fi ;;
        load | loadfull | hubfull)
            has_saves
            copy keys "$t"
            simple "$t" "$t" ;;
        full)
            # Saving over an older save on a card with n bytes left: either
            # the new save, or a message and the older save.
            has_saves
            for n in 0 3 40 5000 90000 140000 200000 250000 280000 300000 400000; do
                copy keys full
                sed "s/CARD/$n/" "$here/strife/full.txt" > "$work/full.txt"
                run full "$work/full.txt" "full-$n"
                r=$?
                run full "$here/strife/check.txt" "full-$n-check" || r=1
                box=$(sed -n 's/.*after: box=\([0-9]\).*/\1/p' "$work/full-$n.log")
                map=$(which_map "$work/full-$n-check.log")
                # The older save is on map 2, the new one on map 1.
                case "$box-$map" in 1-2 | 0-1) ;; *) r=1 ;; esac
                result "full card, $n bytes free: message $box, then the save of map $map" $r
            done ;;
        cut)
            # The power goes at the n-th write of a save, for every n.
            has_saves
            old=0 new=0 n=1
            while :; do
                copy keys cut
                sed "s/CUT/$n/" "$here/strife/cut.txt" > "$work/cut.txt"
                run cut "$work/cut.txt" cut
                r=$?
                [ $r = 77 ] || break
                run cut "$here/strife/check.txt" cut-check || {
                    result "power cut at write $n: the slot loads" 1
                    cp "$work/cut-check.log" "$work/cut-$n-check.log"
                }
                case "$(which_map "$work/cut-check.log")" in 2) old=$((old + 1)) ;; 1) new=$((new + 1)) ;; esac
                if find "$work/cut/strife/strife1" -name '*.new' -o -name '*.old' | grep -q .; then
                    result "power cut at write $n: no folders left" 1
                fi
                n=$((n + 1))
            done
            [ $r = 0 ] && [ $((old + new)) = $((n - 1)) ] && [ $n -gt 10 ]
            result "power cut at each of $((n - 1)) writes: then the older save $old times, the new one $new times" $? ;;
        *) result "$t: no such test" 1 ;;
    esac
done
exit $failed
