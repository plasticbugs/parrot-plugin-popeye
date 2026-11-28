#!/bin/sh
# test/pp/build.sh OUT -- the Mac host (test/pp/pphost.c) with the board, its
# picture and sound, and the kit's lib/, for the comparisons with MAME
set -e
kit=$(cd "$(dirname "$0")/../.." && pwd)
sdk=$kit/sdk/firmware/revc/sdk
out=${1:?test/pp/build.sh OUT}
${CC:-cc} -std=c11 -O2 -g -Wall -Wextra -Wno-missing-field-initializers -I"$kit/src" -I"$kit/lib" -I"$sdk" \
    "$kit/test/pp/pphost.c" "$kit/src/pp.c" "$kit/src/pproms.c" "$kit/src/ppvid.c" "$kit/src/ppcv.c" "$kit/src/ppsnd.c" \
    "$kit/lib/arcade/arcroms.c" "$kit/lib/arcade/arcscreen.c" "$kit/lib/arcade/arclist.c" "$kit/lib/scalen/scalen.c" \
    "$kit/lib/ay8910/ay8910.c" "$sdk/swzip.c" "$sdk/../sdplayer/fsro.c" -lm -o "$out" 2>&1 | grep -v 'reducing alignment' >&2 || true
[ -x "$out" ]
