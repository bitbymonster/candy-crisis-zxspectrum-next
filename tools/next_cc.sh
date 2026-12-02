#!/bin/sh
# One C file of the Next build: compiled to an object by zcc, with its header dependencies
# written for ninja by z88dk's preprocessor (ucpp: zcc itself has no option for them).
# Each file is compiled on its own (meson.build), so ninja runs them in parallel and redoes
# only those whose source or headers changed; the .nex is then linked from the objects.
#
# Usage: tools/next_cc.sh Z88DK DEPFILE OUT SRC [-D/-I options...] [--fast] [--bss=SECTION]
#   --fast         compiled for speed, not size (as s3mplay's code is: the music's)
#   --bss=SECTION  its global variables in SECTION too (sdcc's --dataseg moves only those with
#                  values): compiled to asm, its bss_compiler and data_compiler sections renamed
#                  there, then assembled.  For the music's pages, whose data is not in main
#                  memory (src/next_mem.h).
z=$1
dep=$2
out=$3
src=$4
shift 4
fast=
bss=
for a in "$@"; do
    shift
    case $a in
    --fast) fast=1 ;;
    --bss=*) bss=${a#--bss=} ;;
    *) set -- "$@" "$a" ;;
    esac
done
export ZCCCFG="$z/lib/config"
export PATH="$z/bin:/usr/bin:/bin"
# (the same predefined macros as zcc gives ucpp for +zxn -clib=sdcc_iy, so that the same
# headers are found; it writes the dependencies to its standard output)
z88dk-ucpp -MM -MT "$out" -D__ZXNEXT -D__Z80 -D__Z80__ -D__Z80N -D__SDCC_IX -D__Z88DK_NEWLIB \
    -D__Z88DK -D__SDCC -isystem "$z/include/_DEVELOPMENT/common" "$@" "$src" >"$dep" || exit 1
if [ -n "$fast" ]; then
    opt=-O2
else
    opt=--opt-code-size
fi
if [ -z "$bss" ]; then
    exec zcc +zxn -clib=sdcc_iy -SO2 --max-allocs-per-node20000 $opt "$@" -c "$src" -o "$out"
fi
zcc +zxn -clib=sdcc_iy -SO2 --max-allocs-per-node20000 $opt "$@" -S "$src" -o "$out.1.asm" || exit 1
sed -e "s/SECTION bss_compiler/SECTION $bss/" -e "s/SECTION data_compiler/SECTION $bss/" \
    "$out.1.asm" >"$out.2.asm" || exit 1
exec zcc +zxn -clib=sdcc_iy -c "$out.2.asm" -o "$out"
