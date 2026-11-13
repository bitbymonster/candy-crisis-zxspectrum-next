#!/bin/sh
# The port's game logic against the original's, tick by tick (notes/progress.md): for each level
# and seed, the original (tools/reference/build.py, built into gen/reference) and the port's
# logic (src/game, built here for the host with the same trace, tools/reference/trace.c) play a
# CPU-vs-CPU game to its end, then for each level and monkey a one-player game against the
# computer, the player pressing keys at random (trace.c trace_keys), and tools/trace_compare.py
# compares their traces; then for each level and solo seed, solitaire (nobody on the right), the
# computer playing.  Prints a line a game; exits non-zero if any differs.
#
# Then the tutorial, to its end, unless TUTORIAL is "".
#
# Usage: tools/logic_check.sh [LEVELS] [SEEDS] [MONKEYS] [SOLOS] [TUTORIAL]
#   (defaults: 1-12, seeds 1 2 3, monkeys 1 2, solo seeds 1, the tutorial; "" for none)
here=$(cd "$(dirname "$0")/.." && pwd)
levels=${1:-"1 2 3 4 5 6 7 8 9 10 11 12"}
seeds=${2-"1 2 3"}
monkeys=${3-"1 2"}
solos=${4-"1"}
tutorial=${5-"1"}
res=${CC_RES:-$HOME/Developer/opensource/CandyCrisis/CandyCrisisResources}
checkout=$(dirname "$res")
out=$here/gen/logic
mkdir -p "$out"
py=$here/.venv/bin/python
"$py" "$here/tools/reference/build.py" "$checkout" "$here/gen/reference" >/dev/null || exit 1
cc -O1 -std=gnu11 -w -DPORT_AI_EXACT -DPORT_ORIGINAL_TEXT -I"$here/src/game" -I"$here/tools/reference" "$here"/src/game/*.c \
    "$here/tools/reference/trace.c" "$here/tools/reference/port_main.c" -o "$out/port_trace" || exit 1
failed=0
# game NAME, then the environment for both
game() {
    name=$1
    shift
    ref=$out/ref_$name.txt
    port=$out/port_$name.txt
    (cd "$here/gen/reference" && env SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy CC_RES="$res" \
        CC_TRACE="$ref" "$@" ./candycrisis_ref)
    env CC_TRACE="$port" "$@" "$out/port_trace"
    result=$("$py" "$here/tools/trace_compare.py" "$ref" "$port") || failed=1
    echo "$name: $(echo "$result" | head -1)"
}
for level in $levels; do
    for seed in $seeds; do
        game "l${level}_s${seed}" CC_TRACE_LEVEL=$level CC_TRACE_SEED=$seed
    done
    for monkey in $monkeys; do
        game "l${level}_m${monkey}" CC_TRACE_LEVEL=$level CC_TRACE_MONKEY=$monkey
    done
    for solo in $solos; do
        game "l${level}_solo${solo}" CC_TRACE_LEVEL=$level CC_TRACE_SEED=$solo CC_TRACE_SOLO=1
    done
done
[ -n "$tutorial" ] && game tutorial CC_TRACE_TUTORIAL=1
[ $failed = 0 ] && echo "all the same" || echo "FAILED"
exit $failed
