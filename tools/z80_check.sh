#!/bin/sh
# The port's game logic as sdcc compiles it for the Z80 (16-bit int, sdcc's code), against the
# original, tick by tick: as tools/logic_check.sh, but the port's side is built with z88dk for
# its generic Z80 target (+test, sdcc, Z80N instructions) and run by z88dk's Z80 simulator
# (z88dk-ticks, as a Z80N: the library multiplies with its mul), its trace (tools/reference/trace.c, TRACE_FIXED) printed to stdout.  Uses the
# reference traces tools/logic_check.sh left in gen/logic (run that first).
#
# Usage: tools/z80_check.sh [LEVELS] [SEEDS] [MONKEYS] [SOLOS] [TUTORIAL]   (defaults as logic_check.sh's)
#   ($CC_TRACE_TICKS: the ticks, as logic_check.sh was given)
here=$(cd "$(dirname "$0")/.." && pwd)
levels=${1:-"1 2 3 4 5 6 7 8 9 10 11 12"}
seeds=${2-"1 2 3"}
monkeys=${3-"1 2"}
solos=${4-"1"}
tutorial=${5-"1"}
z=/Users/ascii/Developer/specnext/z88dk-2.4
out=$here/gen/z80
mkdir -p "$out/obj"
py=$here/.venv/bin/python
zcc() {
    env ZCCCFG=$z/lib/config PATH=$z/bin:/usr/bin:/bin zcc +test -compiler=sdcc -clib=z80n -SO2 \
        --max-allocs-per-node20000 --opt-code-size -DPORT_AI_EXACT -DPORT_ORIGINAL_TEXT -I"$here/src/game" -I"$here/tools/reference" "$@"
}
# the game's files, compiled again only when changed; and two variants, as all of it is more
# than the simulator's 64K: control.c without the computer player and hiscore.c without the high
# scores (for the tutorial, which has no computer player and never ends), and tutorial.c without
# the tutorial (for the other games)
mkdir -p "$out/obj_ai" "$out/obj_tut"
compile() { # FILE OBJECT [FLAGS]
    if [ ! -f "$2" ] || [ -n "$(find "$1" "$here"/src/game/*.h "$here"/tools/reference/trace.h -newer "$2" 2>/dev/null | head -1)" ]; then
        f=$1 o=$2
        shift 2
        zcc "$@" -c "$f" -o "$o" 2>"$o.log" || { cat "$o.log"; exit 1; }
    fi
}
for f in "$here"/src/game/*.c "$here"/src/game/*.asm "$here/tools/reference/port_main.c"; do
    compile "$f" "$out/obj/$(basename "$f" | sed 's/\.[a-z]*$//').o"
done
compile "$here/src/game/control.c" "$out/obj_tut/control.o" -DPORT_TRACE_NO_AI
compile "$here/src/game/hiscore.c" "$out/obj_tut/hiscore.o" -DPORT_TRACE_NO_HISCORE
compile "$here/src/game/tutorial.c" "$out/obj_ai/tutorial.o" -DPORT_TRACE_NO_TUTORIAL
failed=0
# game NAME LEVEL SEED MONKEY [SOLO] [TUTORIAL]
game() {
    ref=$here/gen/logic/ref_$1.txt
    [ -f "$ref" ] || { echo "$1: no reference trace (run tools/logic_check.sh)"; failed=1; return; }
    zcc -DTRACE_FIXED -DTRACE_LEVEL="$2" -DTRACE_SEED="$3" -DTRACE_MONKEY="$4"UL -DTRACE_SOLO="${5:-0}" -DTRACE_TUTORIAL="${6:-0}" -DTRACE_TICKS="${CC_TRACE_TICKS:-20000}"L \
        -c "$here/tools/reference/trace.c" -o "$out/trace_$1.o" 2>/dev/null || { failed=1; return; }
    if [ "${6:-0}" = 1 ]; then objs="$(ls "$out"/obj/*.o | grep -v -e '/control\.o$' -e '/hiscore\.o$') $out/obj_tut/control.o $out/obj_tut/hiscore.o"
    else objs="$(ls "$out"/obj/*.o | grep -v '/tutorial\.o$') $out/obj_ai/tutorial.o"; fi
    zcc $objs "$out/trace_$1.o" -o "$out/game_$1.bin" 2>"$out/link.log" || { cat "$out/link.log"; failed=1; return; }
    size=$(wc -c <"$out/game_$1.bin")
    [ "$size" -le 65536 ] || { echo "$1: $size bytes, more than the simulator's 64K"; failed=1; return; }
    "$z/bin/z88dk-ticks" -mz80n -counter 999999999999 "$out/game_$1.bin" 2>&1 | grep "^t[0-9]" >"$out/z80_$1.txt"
    result=$("$py" "$here/tools/trace_compare.py" "$ref" "$out/z80_$1.txt") || failed=1
    echo "$1: $(echo "$result" | head -3 | tr '\n' ' ')"
}
for level in $levels; do
    for seed in $seeds; do
        game "l${level}_s${seed}" "$level" "$seed" 0
    done
    for monkey in $monkeys; do
        game "l${level}_m${monkey}" "$level" 1 "$monkey"
    done
    for solo in $solos; do
        game "l${level}_solo${solo}" "$level" "$solo" 0 1
    done
done
[ -n "$tutorial" ] && game tutorial 1 1 0 0 1
[ $failed = 0 ] && echo "all the same" || echo "FAILED"
exit $failed
