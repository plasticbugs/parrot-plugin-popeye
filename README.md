# Popeye

Nintendo's 1982 arcade game Popeye on the ColecoVision. It runs the
arcade board's own program from your MAME set, so it plays like the
arcade.

## Controls

- Stick, or a USB pad's d-pad or left stick: move (4 ways, the last one pressed wins)
- Either fire button, or a pad's A, B, X or Y: punch
- Keypad `*` or `#`, or a pad's minus (Select): coin
- Keypad 1, or a pad's plus (Start): one player
- Keypad 2: two players (they take turns on controller 1)
- Keypad 3, or a pad's Home button: the settings page (lives, difficulty and the other DIP switches)
- RESET, or both fire buttons and `*` held for 2 seconds: back to the cart's menu

## What it needs

- MAME's `popeye.zip` (the "popeye" set, MAME 0.288), anywhere on the card, as the zip or as its 13 loose files. The cart looks for `/ARCADE/popeye.zip` first. If it isn't there, the cart asks you to pick it the first time and remembers where it is. For loose files, pick any one of them. Cart firmware older than 1.11 looks only in `/ARCADE` and `/POPEYE`, and at `/POPEYE.ZIP`.
- Without them it shows which ROMs are missing.
- Settings are kept in `popeye.dip` next to the set, with cart firmware 1.14 or later. Changing one restarts the game.
- For a USB pad, a powered USB hub between the pad and the cart.

## Credits

- MAME 0.288's Popeye driver (`popeye.cpp`, `nl_popeye.cpp`), by smf, Nicola Salmoria and Couriersud, BSD 3-Clause: <https://github.com/mamedev/mame>
- MAME 0.288's Z80 (Juergen Buchmueller, Andrei I. Holub), scheduler (Aaron Giles) and AY-3-8910 (Couriersud), in C in the plugin kit's `lib/`, BSD 3-Clause: <https://github.com/mamedev/mame>
- Parrot Cart plugin template and SDK, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-template>
- TinyUSB, by Ha Thach and contributors, MIT: <https://github.com/hathach/tinyusb>
- OGX-Mini's Xbox pad drivers, by wiredOpposite, OpenStickCommunity, Jason Skuby and Ryan Wendland, MIT: <https://github.com/wiredopposite/OGX-Mini>
- Raspberry Pi Pico SDK, BSD 3-Clause: <https://github.com/raspberrypi/pico-sdk>

Popeye is a trademark of its owner. This plugin isn't made or approved by them. No ROMs come with this plugin.

Source: <https://github.com/plasticbugs/parrot-plugin-popeye>

## License

BSD-3-Clause. See LICENSE. THIRD-PARTY.md lists the parts that came from other projects.

## How it works

The board is MAME 0.288's driver in C (`src/pp.c`): the Z80 at 4 MHz
with the scrambled program decrypted at load, the NMI and watchdog
taken from the I register, the protection chip, the sprite DMA at each
VBLANK and the AY-3-8910 at 2 MHz. The picture (`src/ppvid.c`) is drawn
the way MAME draws it, sprites in the hardware's 64 places a line.

MAME's screen is 512 x 448, and every layer is drawn at twice its
pixel size, so the console gets the board's picture at half size,
256 x 224 (`src/ppcv.c`):

- The score line is the top 8 lines, at full size, 14 pixels in from each edge.
- The rest, 216 lines, is scaled to 184 lines (32 pairs of lines become one), keeping every column.
- Sprites are 8 x 8 instead of 16 x 16.
- Colours map to the TMS9918's 15 by the game's palette bank.
- Only the lines that changed since the last picture are made again.

The sound (`src/ppsnd.c`) is the AY's three outputs through the board's
resistor network from `nl_popeye.cpp`, sent as samples through the
console's DAC.

## Building

```sh
cmake -B build -G Ninja \
  -DPICO_SDK_PATH=$HOME/pico-sdk
ninja -C build
```

That makes `build/POPEYE.CVP`.

## Tests

With MAME's ColecoVision BIOS in `MAME_ROMPATH` and the set in `POPEYE_ROMS`:

```sh
MAME_ROMPATH=~/mame/roms POPEYE_ROMS=~/mame/roms/popeye.zip \
  test/run.sh popeye popeye-usb
```

- `popeye` runs `popeye-noroms`, the screen and note with no ROMs, then 70 seconds of a coin, a start and play (`test/popeye.script`), every list back to back.
- `popeye-usb` does a coin, a start and some play with a USB pad.
- `popeye-dips` (with `POPEYE_ZIP` or `POPEYE_ROMS`) opens the settings page, sets 4 lives and checks `popeye.dip` on the card and Olive's sign in a game, then the same card again, a card whose page is never opened, and a card with no `popeye.dip` (older firmware), where the change works but isn't saved.

`test/pp/build.sh OUT` builds `pphost`, the board on the Mac, which
writes MAME-compare dumps, pictures and sound to check against MAME
(`tools/mame-compare`). `test/pp/armcount.sh POPEYE.ZIP` times each
list on a model of the cart's M33 (`tools/armcount`).

- docs/getting-started.md: installing the tools, and using the card
- docs/testing.md: the tests
- docs/release-checklist.md: what to check before you tag a release
