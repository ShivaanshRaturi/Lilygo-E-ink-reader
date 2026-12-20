# Lilygo E-ink reader

A multi-use e-ink device on the LILYGO T5 4.7 inch ESP32 board.
It has solar power, a microphone and a speaker.

## Planned uses

| Use | Status |
|---|---|
| Display tests (refresh time, 1-bit page turn, ghosting) | Done |
| Book reader for science books (text from the SD card) | Next step |
| Manga and comic reader (16-grey and fast 1-bit pages) | Firmware ready for test (`firmware/manga_reader/`) |
| AI agent (ask with the microphone, answer with the speaker and the screen) | Planned |
| Power monitor (solar input and battery, with the current sensor) | Planned |

![1-bit page turn test](docs/media/2026-12-16_balanced_page_2.jpg)

## Hardware

| Item | Part |
|---|---|
| Main board and display | LILYGO T5 4.7 inch, ED047TC1 e-ink, 960 x 540 px |
| Power | One 70 x 70 mm solar panel on the back, 3.7 V LiPo cell |
| Audio in | I2S microphone |
| Audio out | MAX98357A I2S amplifier and a speaker |
| Power monitor | Current sensor (INA219 or INA226 on I2C) |

## Status (2026-12-16)

| Area | Status |
|---|---|
| Display bring-up | Done |
| Refresh time test | Done: full refresh 1953 ms, 1-bit box 108 ms |
| 1-bit page turn | Done: 168.9 ms for a full page, clean text |
| Pin plan (mic, amplifier, sensor, solar) | Not started |
| Reader firmware (books, menus) | Not started |
| Case | Not started |

## Folders

| Folder | Contents |
|---|---|
| `firmware/` | Test programs, the manga reader and the setup guide (`firmware/README.md`) |
| `tools/` | PC tools (`manga_convert.py`: manga to `.mgb` files for the SD card) |
| `hardware/` | Wiring and pin plan (to come) |
| `case/` | Case CAD files (to come) |
| `docs/JOURNAL.md` | Dated build journal |
| `docs/media/` | Build photos |

## Quick start

1. Install Arduino IDE 2 and the Espressif ESP32 board package 2.0.x (not 3.x).
2. Install the "LilyGo-EPD47" library.
3. Set the Tools menu as in `firmware/README.md`, part 2b.
4. Open `firmware/onebit_test/onebit_test.ino` and upload it.
5. Open the Serial Monitor at 115200 baud and type `n` to turn a page.

## Key results

- The LilyGo-EPD47 1-bit routine sends each byte pair in the wrong order.
  `onebit_test.ino` swaps the bytes (`FIX_1BIT_BYTE_ORDER`).
- In the library, the white pulse is in 1 us units and the black pulse is in 0.1 us units.
- A "balanced" drive mode with 2 erase passes gives dark text with almost no ghosting,
  at 168.9 ms for each page turn.

Details: [docs/JOURNAL.md](docs/JOURNAL.md).

## Credits

Display driver: [Xinyuan-LilyGO/LilyGo-EPD47](https://github.com/Xinyuan-LilyGO/LilyGo-EPD47) (based on epdiy).

## Video

Watch the manga reader video on YouTube: [I built my own e-ink manga reader](https://youtu.be/5CVOvLQWrCQ)

[![Manga reader video](https://img.youtube.com/vi/5CVOvLQWrCQ/maxresdefault.jpg)](https://youtu.be/5CVOvLQWrCQ)

## License

The code in this repository is under the MIT License. See [LICENSE](LICENSE).
Manga and other books that you read on the device are not part of this repository.
