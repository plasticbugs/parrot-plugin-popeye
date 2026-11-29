The first release.

- Popeye from your own MAME 0.288 set. Put `popeye.zip` in `/POPEYE` on the card and the plugin in `/PLUGINS/ARCADE`.
- It runs the arcade board's program, so it plays like the arcade. One or two players take turns, with the console's controller or a USB pad on a powered hub.
- The picture is the board's at half size. The score line keeps its size, and the rest is squeezed a little to fit the TV's 192 lines.
- The sound is the board's AY-3-8910, played through the console as samples.

It's made with MAME 0.288's Popeye driver and chips (BSD 3-Clause), the Parrot Cart plugin template and SDK (MIT), TinyUSB (MIT) and the Raspberry Pi Pico SDK (BSD 3-Clause). The README and THIRD-PARTY.md have the full credits. The plugin has no ROMs in it.

Source: https://github.com/plasticbugs/parrot-plugin-popeye/tree/v0.1.1
