# Changfengpan — touchscreen riichi mahjong scoreboard

[中文完整说明](README.zh_CN.md)

For **Waveshare ESP32-S3-Touch-LCD-1.54, 16 MB Flash / 8 MB Octal PSRAM** only. This is the touchscreen multi-app desktop edition, not the FoloToy button edition or Atom Lite firmware.

Manual scoring works offline. Xiaozhi adds online voice commands and device-calculated previews; review and confirm on the touchscreen. Each new riichi interrupts the current riichi music, randomly selects an MP3 in the SD card's `music/` directory and loops that track. Successfully cancelling any player's riichi, by touch or magnet removal, stops the music. You can also tap any player card, then “停止音乐” (Stop music), to stop this playback. Any new riichi, including a declaration by the same player after cancelling, can play again. Consecutive selections may repeat. Without an available MP3, an embedded spoken cue plays once. Entering Xiaozhi stops riichi music to free the audio channel.

The current source also supports an optional [Atom Lite wireless reed-switch companion](docs/WIRELESS_RIICHI.md): closure declares riichi, opening cancels this hand's declaration and refunds its stick, with four debounced inputs and idempotent events. The Atom uses its own separate firmware under `accessories/atom-lite/`.

This repository contains source and build instructions; it does not include a prebuilt firmware image. To build, install ESP-IDF 5.5.3 and follow [building](docs/BUILD.zh_CN.md). To flash an existing compatible installation while keeping saved game/network data, use the update workflow in [flashing](docs/FLASHING.zh_CN.md). A first-time install replaces firmware and clears NVS (game, Wi-Fi and binding settings).

The project is only for Waveshare ESP32-S3-Touch-LCD-1.54. Check the exact board yourself: ESP32-S3 chip detection cannot identify the board model. Never flash an application-only binary at address zero.

See [flashing](docs/FLASHING.zh_CN.md), [usage](docs/USAGE.zh_CN.md), [building](docs/BUILD.zh_CN.md), [release verification](docs/RELEASE.zh_CN.md), and [third-party licenses](docs/THIRD_PARTY.zh_CN.md). The source tree excludes local credentials, raw serial logs, build products and device flash backups.
