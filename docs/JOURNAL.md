# E-ink reader build journal

This journal records each step of the e-ink reader build, with the date.
At the end of the build, we use it to make three outputs:

1. A GitHub repository with the code, files and build notes.
2. A PDF manual that tells how to operate the device.
3. A video of the build: a long YouTube video, or a 2-minute short video.

## 1. Build plan (from the project goal)

| Item | Part |
|---|---|
| Main board and display | LILYGO T5 4.7 inch, ED047TC1 e-ink, 960 x 540 px |
| Power | One 70 x 70 mm solar panel on the back, 3.7 V LiPo cell |
| Audio in | Microphone (I2S) |
| Audio out | MAX98357A I2S amplifier and a speaker |
| Power monitor | Current sensor (INA219 or INA226 on I2C) |
| Use | Reader for science books |
| Case | Not designed yet |

## 2. Status

| Area | Status |
|---|---|
| Display bring-up | Done (2026-12-15) |
| Refresh time test | Done (2026-12-15) |
| 1-bit page-turn test | Done (2026-12-16): 168.9 ms page turn, clean text |
| Board version (S3 or WROVER) | ESP32-S3 (confirmed 2026-12-16) |
| Pin plan for mic, amplifier, sensor, solar | Not started |
| Solar charge circuit | Not started |
| Manga reader (converter, SD card, touch) | Works on the board (2026-12-17), in PR 2 |
| Book reader for text (science books) | Not started |
| Case | Not started |
| Manual, repository, video | Not started |

## 3. Log

### 2026-12-15: Display bring-up

- The display arrived. Work on the display started.
- Library: Xinyuan-LilyGO/LilyGo-EPD47 (based on epdiy).
- Toolchain: Arduino IDE 2 with the Espressif ESP32 board package 2.0.14.
  The library needs a 2.0.x package. It does not work with 3.x.
- PSRAM must be on (OPI PSRAM on the S3 version).
- Test program `ereader_hello` shows a title, a page of science text with word wrap,
  and the battery voltage. BUTTON_1 changes the page.
- The upload was a success and the display showed the text.
- Files: `firmware/ereader_hello/`, `firmware/ereader_hello_arduino/`.
- The README has a table of the pins that the board uses:
  `firmware/README.md`, part 5.

### 2026-12-15: Refresh time test

- Program: `firmware/refresh_test/refresh_test.ino`.
- Partial tests use a 320 x 80 px box.

| Mode | Average | Updates each second |
|---|---|---|
| A Full refresh | 1952.7 ms | 0.51 |
| B Partial, 4-cycle clear + 16 grey | 941.9 ms | 1.06 |
| C Partial, 1-cycle clear + 16 grey | 490.7 ms | 2.04 |
| D Partial, 16 grey, no clear | 340.3 ms | 2.94 |
| E Partial, 1-bit | 107.8 ms | 9.28 |

- Display power-on time: 0.7 ms. Thus we can turn off the display power after each page.
- The runs are the same to less than 1 ms, because the display driver sets the time.
- Each clear cycle adds about 150 ms.
- Decision (proposed): use 1-bit mode for normal page turns, a full refresh after
  every 10 page turns, and 16-grey mode only for pages with diagrams.

### 2026-12-15: 1-bit page-turn test (program sent)

- Program: `firmware/onebit_test/onebit_test.ino`.
- Test 1: time against area height (60 to 540 rows).
- Test 2: pulse time and number of black passes, for dark and clean text.
- Test 3: ghosting after 20 page turns, then a full refresh.
- Results: see the 2026-12-16 entries.

### 2026-12-16: 1-bit page turn, problems and fixes

This step took 5 test rounds. Each round found one problem.

| Round | What we saw | Cause | Fix |
|---|---|---|---|
| 1 | Text broken into pieces (page turn 221 ms) | Library bug: `epd_draw_frame_1bit` sends each pair of bytes in the wrong order, so 8-pixel blocks swap | Swap each byte pair before sending (`FIX_1BIT_BYTE_ORDER`) |
| 2 | Page 1 dark, next pages light | Units trap: white pulse is in 1 us, black pulse in 0.1 us. White drive was 10 times stronger than black | Black pulse 400 (40 us), white 2 x 50 us |
| 3 | Ghost of old text in the background | White step weaker than black step | New "balanced" mode: own row output; in each pass text goes black and all other pixels go white with the same force |
| 4 | Footer written over the text | One full chapter on each page | Real pagination: wrap all text, 8 lines per page, rest goes to the next page |
| 5 | Page 1 darker than others; faint ghosts | Full refresh used 16-grey drawing; old letters needed more white drive | Full refresh = clear + same 1-bit drive; 2 "erase" passes that drive only changed pixels |

Final settings (balanced mode, `c 2`):

| Setting | Value |
|---|---|
| Black pulse | 400 (40 us for each row) |
| Erase passes (changed pixels only) | 2 |
| Balanced passes | 3 |
| Auto full refresh | after each 15 page turns |
| Page turn time | 168.9 ms (stable to 0.1 ms) |
| Full refresh time | about 0.75 s (was 1.95 s) |

- Layout: 34 lines of test text, 8 lines on each page, 5 pages. Footer: page number at left, mode at right.
- Result: dark, clean text on all pages. Page turn is about 11 times faster than the first full refresh.
- Program: `firmware/onebit_test/onebit_test.ino`. Commands are in `firmware/README.md`, part 7.
- Photos: `docs/media/2026-12-16_*.jpg` (see the media log).

### 2026-12-16: Manga reader, first version

- Board version: ESP32-S3. SD card: 4 GB microSD.
- Source: one manga volume as a CBZ file (322 MB).
- PC converter `manga_convert.py` (also as one Google Colab cell) makes one `.mgb` file
  for each book. Each screen has a 16-grey image and a 1-bit image.
- Firmware `manga_reader.ino` reads `.mgb` files from the `/manga` folder on the SD card.
- Modes: GREY (16 grey, about 2 s, default), FAST (1-bit, about 170 ms), AUTO (FAST, then grey after 3 s).
- Layout: landscape, two pages side by side, manga order (right to left).
- Panel mode: the converter cuts each page along the gaps between panels, so the art shows bigger.
- Auto orientation: each screen is portrait or landscape, whichever shows the art bigger.
- Touch: GT911 touch panel with the SensorLib library.
- Code: [PR 2](https://github.com/ShivaanshRaturi/Lilygo-E-ink-reader/pull/2), files in `manga-reader/`.

### 2026-12-17: Manga reader, first test on the board

- The reader works on the board with the full volume.
- Problems from the first test, and fixes:

| Problem | Fix |
|---|---|
| Panels with black gaps were not cut | Converter cuts along deep-black gaps too, and removes black borders |
| Portrait screens upside down | Portrait screens turn the other way: hold the reader with the USB port at the bottom |
| Touch zones not clear | 3 equal zones: BACK, MENU, NEXT, and a help screen at the first start |
| Help text ran off the screen | Shorter lines; long menu titles end with "..." |

- Photos (2026-12-17, 4:34 PM IST): manga pages, panels and the cover on the board,
  in two display modes. See the media log.

### 2026-12-16: Journal started

- This journal started from the project notes and the display bring-up files.

## 4. Open items

1. Build the text book reader on the balanced 1-bit page turn (books from the SD card).
2. Make the pin plan for the microphone, the MAX98357A, the current sensor and the solar input.
3. Get photos and short video clips at each step, for the manual and the video.

## 5. Media log

Record each photo or video clip here, with the date and what it shows.

| Date | File | What it shows |
|---|---|---|
| 2026-12-16 | media/2026-12-16_1bit_garbled_byte_order.jpg | Round 1: text broken by the library byte-order bug |
| 2026-12-16 | media/2026-12-16_1bit_ghost_and_footer_overlap.jpg | Rounds 3-4: dark text, ghost text, footer over the text |
| 2026-12-16 | media/2026-12-16_balanced_page_1.jpg to _5.jpg | Round 5 input: pages 1-5, page 1 darker, faint ghost on page 5 |
| 2026-12-17 | (not in this repository) | 7 photos of the manga reader with a published manga. They are kept private because of copyright. The YouTube video shows the reader. |

### Media still needed (requested 2026-12-16)

| No. | Type | What to record | Use |
|---|---|---|---|
| 1 | Photo | Board front and back, on a plain surface, with the chip text readable | Repository, manual, board version |
| 2 | Photo | All parts on one table: board, solar panel, mic, MAX98357A, speaker, current sensor, LiPo | Repository, video intro |
| 3 | Photo | Arduino IDE Tools menu with the board settings | Manual, repository |
| 4 | Photo | Serial Monitor with the 168.9 ms result | Repository |
| 5 | Video, 10-15 s | Full 16-grey refresh (the flashes), then 5 page turns in 1-bit mode. Phone on a stand, no hand in view | Video: "before and after" |
| 6 | Video, 5 s | One page turn in slow motion (phone slow-motion mode) | Short video |
| 7 | Video, 10 s | Old 1-bit settings (`c 0`, `p 50`): light text and ghost text. Then the final settings | Video: problem and fix |
| 8 | Photo | Close-up of text on the screen, old settings and final settings | Repository, video |

Tips: use daylight from the side, not from the front, because the screen shows reflections.
Keep the phone in the same position for all clips. Use 1080p at 30 or 60 fps.

## 6. Notes for the final outputs

- Repository: use the `firmware/` folder as the first part. Add a hardware folder
  (wiring, pin plan), a case folder (CAD files) and a docs folder (this journal, the manual).
- Manual: include charge, power on, page turn, book upload, audio and battery data.
- Short video idea: the e-ink screen refreshes, and text writes itself onto the page,
  in the visual style of the Deathly Hallows book (dark, old-paper, ink-hand style).
  Use only the style as an idea. Use our own text, not text from the book.
  Style reference material: requested from Shivaansh on 2026-12-16.

- Copyright: the manga in the 2026-12-17 photos is a published book. Keep these photos in the
  private repository only. Use free or own content in a public repository and in the video.
