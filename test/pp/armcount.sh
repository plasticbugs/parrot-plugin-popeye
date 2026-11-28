#!/bin/sh
# test/pp/armcount.sh POPEYE.ZIP [armcount.py options] -- the plugin's time
# for each list on the cart's M33 (the kit's tools/armcount), with each
# file built as CMakeLists.txt builds it: the board, picture and sound
# -O3 -fno-data-sections, the rest -O2. BENCH_CFLAGS=-DBENCH_WHOLE makes
# every picture whole, the worst case (a screen that scrolls or shakes). ARM_PY is a Python with
# tools/armcount/requirements.txt (default ~/armcount-venv/bin/python3).
#   test/pp/armcount.sh ~/roms/popeye.zip --lists 1800 --from 400
set -e
kit=$(cd "$(dirname "$0")/../.." && pwd)
zip=${1:?test/pp/armcount.sh POPEYE.ZIP [armcount.py options]}
shift
sdk=$kit/sdk/firmware/revc/sdk
o=${TMPDIR:-/tmp}/popeye-armcount
rm -rf "$o"; mkdir -p "$o"
cc="arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -march=armv8-m.main+fp+dsp -mfloat-abi=softfp -std=c11
    -ffunction-sections -DPICO_ON_DEVICE=1 -I$sdk -I$kit/lib -I$kit/src"
hot="-O3 -fno-data-sections"
# shellcheck disable=SC2086
$cc $hot -DZ80_NO_TRACE -DZ80_COMPACT=1 -c "$kit/src/pp.c" -o "$o/pp.o"
for f in src/ppcv.c src/ppsnd.c lib/ay8910/ay8910.c lib/scalen/scalen.c; do
    # shellcheck disable=SC2086
    $cc $hot -c "$kit/$f" -o "$o/$(basename "$f" .c).o"
done
for f in test/pp/bench.c src/pproms.c src/ppvid.c lib/arcade/arclist.c lib/arcade/arcdac.c lib/arcade/arcscreen.c \
         lib/arcade/arcroms.c sdk/firmware/revc/sdk/swzip.c; do
    # shellcheck disable=SC2086
    $cc -O2 -fdata-sections $BENCH_CFLAGS -c "$kit/$f" -o "$o/$(basename "$f" .c).o"
done
# shellcheck disable=SC2086
$cc "$o"/*.o -nostartfiles -T "$kit/tools/armcount/bench.ld" --specs=nosys.specs -Wl,--gc-sections -lm -o "$o/bench.elf"
"${ARM_PY:-$HOME/armcount-venv/bin/python3}" "$kit/tools/armcount/armcount.py" "$o/bench.elf" --load bench_data="$zip" "$@"
