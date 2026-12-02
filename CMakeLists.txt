# Popeye: Nintendo's 1982 arcade game Popeye, played from your own MAME set.
#
#   cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
#   ninja -C build                     -> build/POPEYE.CVP
#
# and copy the .CVP into the card's /PLUGINS folder (docs/getting-started.md).
# Made by tools/new-plugin.py.
cmake_minimum_required(VERSION 3.13)
include(cmake/parrotcart.cmake)
project(popeye C CXX ASM)
parrotcart_init()

# The same source makes the same file, whenever and wherever it's built (your
# Mac today, GitHub's release build tomorrow): __DATE__ and __TIME__ come from
# SOURCE_DATE_EPOCH, fixed here (2026-11-28).
set(BUILD_EPOCH 1795824000)
set(CMAKE_C_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})
set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})

add_executable(popeye src/main.c src/pp.c src/pproms.c src/ppvid.c src/ppcv.c src/ppsnd.c)
target_sources(popeye PRIVATE
    ${PARROTCART_DIR}/lib/arcade/arclist.c ${PARROTCART_DIR}/lib/arcade/arcdac.c
    ${PARROTCART_DIR}/lib/arcade/arcscreen.c ${PARROTCART_DIR}/lib/arcade/arcroms.c
    ${PARROTCART_DIR}/lib/ay8910/ay8910.c ${PARROTCART_DIR}/lib/scalen/scalen.c
    ${PARROTCART_DIR}/lib/dips/dips.c ${PARROTCART_DIR}/lib/dips/dipscard.c
    ${PARROTCART_SDK}/sdk/swzip.c)
parrotcart_frames(popeye BACK_TO_BACK)  # lists with samples, back to back (lib/arcade)

# The board (pp.c includes lib/z80's core and lib/sched) and the picture's
# and sound's hot loops: -O3, and without -fdata-sections, so each file's
# variables are reached from one base address. The core's trace is the
# Mac's only. Z80_COMPACT=1 calls the core's ALU helpers instead of
# inlining them: 15 KB less RAM for 2% of its speed (lib/z80/README.md).
set_source_files_properties(src/pp.c PROPERTIES COMPILE_OPTIONS "-O3;-fno-data-sections" COMPILE_DEFINITIONS "Z80_NO_TRACE;Z80_COMPACT=1")
set_source_files_properties(src/ppcv.c src/ppsnd.c ${PARROTCART_DIR}/lib/ay8910/ay8910.c ${PARROTCART_DIR}/lib/scalen/scalen.c
    PROPERTIES COMPILE_OPTIONS "-O3;-fno-data-sections")

# The features (docs/features.md). Each one links its code, sets up the
# USB port with only what it needs, and puts its flag in the .CVP's USES:
#   PADS KEYBOARD MOUSE MIDI_IN   the USB port as a host, through a powered hub
#   MIDI_OUT                      the USB port as a MIDI device, on a computer
#   PSRAM                         the 8 MB PSRAM
#   CARD                          the card: files and saves (a plugin with
#                                 OPENS needs it to read its file)
# To add one later, add its word here and its code to src/main.c.
cvcart_features(popeye PADS CARD)
# The USB code at -Os, as the kit builds it now (its CVUSB_OPTIMIZE): only
# core 0 runs it, from a 1 ms timer, and at -O3 it took the RAM the
# settings page needs.
file(GLOB_RECURSE usb_os ${PICO_TINYUSB_PATH}/src/*.c)
foreach(f cvpad.c swpro.c hidpad.c xinput.c cvusb.c)
    list(APPEND usb_os ${PARROTCART_SDK}/sdk/${f})
endforeach()
set_property(SOURCE ${usb_os} APPEND PROPERTY COMPILE_OPTIONS -Os)
# The settings page's file (lib/dips) is made by the menu (firmware 1.14,
# USES dips below): fsro's code that makes files would take 20 KB of RAM.
set_property(SOURCE ${PARROTCART_DIR}/lib/dips/dipscard.c APPEND PROPERTY COMPILE_DEFINITIONS DIPS_NO_CREATE)

# The plugin (docs/plugin-rules.md): the ID is yours for good; the version
# is the release's tag without its v.
cvcart_plugin(popeye ID parrotcart.popeye NAME "Popeye" VERSION 0.1.6 BY "Parrot Cart"
              ICON src/icon.txt README README.md FILE POPEYE.CVP
              NEEDS /ARCADE/popeye.zip USES dips)
