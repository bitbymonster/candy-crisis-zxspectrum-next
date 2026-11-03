#!/bin/sh
# One C file of the Next build: compiled to an object by zcc, with its header dependencies
# written for ninja by z88dk's preprocessor (ucpp: zcc itself has no option for them).
# Each file is compiled on its own (meson.build), so ninja runs them in parallel and redoes
# only those whose source or headers changed; the .nex is then linked from the objects.
#
# Usage: tools/next_cc.sh Z88DK DEPFILE OUT SRC [-D/-I options...]
z=$1
dep=$2
out=$3
src=$4
shift 4
export ZCCCFG="$z/lib/config"
export PATH="$z/bin:/usr/bin:/bin"
# (the same predefined macros as zcc gives ucpp for +zxn -clib=sdcc_iy, so that the same
# headers are found; it writes the dependencies to its standard output)
z88dk-ucpp -MM -MT "$out" -D__ZXNEXT -D__Z80 -D__Z80__ -D__Z80N -D__SDCC_IY -D__Z88DK_NEWLIB \
    -D__Z88DK -D__SDCC -isystem "$z/include/_DEVELOPMENT/sdcc" "$@" "$src" >"$dep" || exit 1
exec zcc +zxn -clib=sdcc_iy -SO2 --max-allocs-per-node20000 --opt-code-size "$@" -c "$src" -o "$out"
