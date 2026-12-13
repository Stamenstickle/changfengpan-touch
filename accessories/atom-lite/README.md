# Atom Lite wireless riichi sender

Companion firmware for the touchscreen scoreboard; **not** the touchscreen firmware itself.

Four normally-open reed switches connect G33/P1, G23/P2, G19/P3, G22/P4 to GND.
Configure the paired scoreboard station MAC in `sdkconfig.defaults`. The receiver
must also allow this Atom's station MAC. ESP-NOW works without hotspot credentials.
Stable closure declares riichi; stable opening cancels the current hand's
declaration and refunds its stick. Closure requires 60 ms stability; opening
requires 500 ms to ignore transient release. A held
magnet never redeclares after settlement; remove and replace it for the next hand.
The current radio region is CN (channels 1-13); adapt the country and scan range
for installations elsewhere.

From the main project directory with ESP-IDF 5.5.3 available:

```text
python tools/build.py --project accessories/atom-lite --isolated reconfigure build
python accessories/atom-lite/tools/package.py
```

For an existing build, change `build/sdkconfig.validation` with `idf.py menuconfig`,
or regenerate that file from the edited defaults before rebuilding. A defaults
file does not override an already generated SDK configuration.

Flash only the Atom, using the exact offsets and matching binaries from its
verified `build/firmware/<sha256>/` archive: bootloader at 0x1000, partition table
at 0x8000, application at 0x10000. Do not use the touchscreen 0x20000 app offset.
Serial output is 115200 baud. A build or package command never flashes by itself.

See [中文接线与操作](../../docs/WIRELESS_RIICHI.zh_CN.md) and
[English usage](../../docs/WIRELESS_RIICHI.md) for pairing, LED meanings and testing.
