#!/bin/sh
# MIT licence (tools/net_test/LICENSE).
# Build the download prototype: tools/net_test/build.sh OUT.nex HOST PORT PATH FILE [CHUNK]   (environment: NT_NOFAST=1 stay at the module's baud, NT_QUIET=1 no progress lines, NT_START=N begin at byte N, NT_BAUD=N only this baud)
#   e.g. build.sh /tmp/nt.nex 192.168.1.77 8080 /candy.dat candy.dat
# FILE is what is written on the SD card, in the folder the .nex is run from.
here=$(cd "$(dirname "$0")" && pwd)
z88dk=${Z88DK:-$here/../../../z88dk-2.4}
out=$1
tmp=$(mktemp -d)
cat > "$tmp/nt_config.h" <<EOF
#define NT_HOST "$2"
#define NT_PORT $3
#define NT_PATH "$4"
#define NT_OUT "$5"
#define NT_CHUNK ${6:-8192}u
#define NT_QUIET ${NT_QUIET:-0}
#define NT_START ${NT_START:-0}UL
#define NT_BAUD ${NT_BAUD:-0}UL
#define NT_NOFAST ${NT_NOFAST:-0}
EOF
env ZCCCFG=$z88dk/lib/config PATH=$z88dk/bin:/usr/bin:/bin zcc +zxn -vn -SO2 -clib=sdcc_iy -startup=30 \
    -I"$tmp" -I"$here/../../lib/zxnet" "$here/net_test.c" "$here/../../lib/zxnet/zxnet.c" -o "${out%.nex}" -create-app -subtype=nex -m
rm -rf "$tmp"
