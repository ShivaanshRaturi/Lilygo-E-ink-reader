# Manga reader

This program shows manga and comic pages from the microSD card.
A PC script converts the pages first. The board only copies the bytes to the display.

## How it works

| Step | Where | What |
|---|---|---|
| 1 | PC | `tools/manga_convert.py` reads a CBZ, ZIP, PDF or a folder of images. |
| 2 | PC | The script removes white borders and puts two pages side by side on one landscape screen (960 x 540), like an open book. |
| 3 | PC | The script makes a 16-grey image and a 1-bit dithered image of each screen, and writes one `.mgb` file. |
| 4 | Board | The program reads the screen from the SD card and shows it. |

Layout rules (default):

- The cover fills one screen alone.
- A double-page spread (wider than high) fills one screen alone.
- All other pages go in pairs. For manga (right to left), the first page of the pair is at the right.

Each screen uses 324 000 bytes in the file. A book of 200 pages (about 100 screens) is about 33 MB.
A 4 GB card holds more than 100 books.

## Page modes

| Mode | Page turn | Image | Note |
|---|---|---|---|
| FAST | About 170 ms + SD read | 1-bit dither (dots for grey) | Full refresh after each 10 turns |
| GREY (default) | About 2 s, the screen flashes | 16 grey levels | Best image |
| AUTO | FAST turn, then GREY after 3 s on the page | Both | Fast to skip pages, good to read |

## 1. Convert a book on the PC

1. Install Python 3.
2. Open a terminal.
3. Run `pip install pillow numpy`.
4. For PDF books, also run `pip install pymupdf`.
5. Run `python tools/manga_convert.py "My Manga 01.cbz" --preview preview`.
6. Open the folder `preview` and look at some pages.
7. If the mid greys are too light, add `--gamma 1.3`. If they are too dark, add `--gamma 0.8`.

Other options:

| Option | Use |
|---|---|
| `--title "Name"` | Name in the menu |
| `--out <folder>` | Output folder |
| `--ltr` | Comics that you read left to right (default: right to left, for manga) |
| `--split` | Cut double pages into two pages |
| `--panels` | Panel mode: cut each page along the white gaps between panels (see below) |
| `--zoom 2.5` | Panel mode: join panels while they show at least 2.5 times bigger than the full page. Higher = fewer panels on each screen |
| `--orient auto` | Panel mode and `--single`: portrait or landscape for each screen, the one that shows the art bigger (default). Also `landscape` or `portrait` |
| `--switch 1.15` | Auto orientation: change only when the other orientation is 1.15 times bigger. Higher = fewer turns of the reader |
| `--page-first` | Panel mode: show the full page before its panels |
| `--single` | One page on each landscape screen (bigger, with white at the sides) |
| `--portrait` | Portrait screen (540 x 960), one page. Add `--rotate ccw` if the pages show upside down |
| `--no-trim` | Keep the white borders |
| `--sharpen` | Sharper line art |
| `--threshold` | 1-bit image without dots (good for pure line art) |
| `--max-pages 10` | Convert only 10 pages, for a test |

### Panel mode

The full page is small on the 4.7 inch screen. Panel mode makes the art bigger:

1. The script finds the white gaps between the panels (rows first, then columns).
2. It puts the panels in reading order: top to bottom, and right to left for manga.
3. It joins panels that are next to each other when the joined area still shows at
   least 85 % as big as the smallest panel alone, or at least `--zoom` times bigger than the full page.
4. Each result fills one screen. With `--orient auto` the script uses portrait for tall
   parts and landscape for wide parts. Turn the reader when the picture turns.

Gaps can be white or black (pages with a black background). A black gap must be deep black.
Limits: a speech bubble or art that crosses a gap stops the cut there. Then you get a larger
part of the page. A page with no white gaps (full-bleed art) shows as a full page.

For CBR or RAR files: extract the file to a folder (for example with 7-Zip), then give the folder to the script.

## 2. Prepare the SD card

1. Format the microSD card as FAT32.
2. Make a folder `manga` in the root of the card.
3. Copy the `.mgb` files into the folder `manga`.
4. Put the card into the board.

## 3. Upload the program

For touch (S3 board with the touch panel):

1. Open Sketch > Include Library > Manage Libraries.
2. Install "SensorLib" by Lewis He. The LilyGo touch example uses version 0.19.
3. If your board has no touch panel, the reader finds no panel and uses the button only.
4. If SensorLib does not compile, set `#define USE_TOUCH 0` near the top of the program.


CAUTION: Use the ESP32 board package 2.0.x. The display library does not work with 3.x.

1. Open `firmware/manga_reader/manga_reader.ino` in Arduino IDE.
2. Set the Tools menu as in `firmware/README.md`, part 2b. PSRAM must be on.
3. Click Upload.
4. Open the Serial Monitor at 115200 baud, with "Newline".

## 4. Use the reader

S3 version (one button, IO21):

| Push | Action |
|---|---|
| Short push | Next page |
| Long push (0.7 s) | Previous page |
| Hold (2.5 s) | Menu |
| Menu: short push | Next line |
| Menu: long push | Select (book, mode, or back) |

Touch (S3 with touch panel): the screen has 3 zones, left, middle and right,
as you hold the reader for the picture now on the screen.

```
+-------------+-------------+-------------+
|    BACK     |    MENU     |    NEXT     |
|  previous   |  book list, |    next     |
|    page     |  mode, help |    page     |
+-------------+-------------+-------------+
```

1. Tap the right third to go to the next page.
2. Tap the left third to go back one page.
3. Tap the middle third to open the menu.
4. In the menu, tap a line to select it.
5. To put NEXT on the left side, select the menu line "Touch: NEXT page on the RIGHT side".
6. To see the zones again, select "Touch help" in the menu. The help also shows at the first start.

Portrait screens: hold the reader with the USB port at the bottom. The zones are the same: left, middle, right as you look at the picture.
The Serial Monitor shows each touch point (`Touch x=... y=...`).

ESP32 (WROVER) version: BUTTON_1 = next page, BUTTON_2 = previous page, BUTTON_3 = menu.

Portrait screens: read them with the USB port at the bottom.
If the portrait pictures show upside down, convert with `--rotate cw` (Colab: `ROTATE = "cw"`).

The reader keeps the last book, the page of each book and the mode in flash memory.
After a restart, it opens the last page that you read.

## 5. Serial commands

| Command | Action |
|---|---|
| `n` / `p` | Next / previous page |
| `g 25` | Go to page 25 |
| `m 0` / `m 1` / `m 2` | Mode FAST / GREY / AUTO |
| `f` | Full refresh of the page |
| `l` | List the books |
| `o 2` | Open book 2 of the list |
| `a 10` | FAST: full refresh after each 10 turns (0 = off) |
| `k 400` | Black pulse (unit 0.1 us) |
| `c 1` | Full clear on the first FAST turn after a grey page (0 = off) |
| `t 3` | AUTO: seconds on a page before the grey image |
| `?` | Status |

Each page turn writes the SD read time and the display time to the Serial Monitor.

## 6. Tests to do on the board

1. Convert 10 pages with `--max-pages 10`.
2. Read the time of 10 page turns in FAST mode. Write down the SD time and the display time.
3. Look for ghost images after 10 FAST turns. If the ghosts are bad, set `a 5`.
4. In GREY mode, look at the text in the speech bubbles. If it is too small, try `--single`.
5. Compare GREY and FAST on a page with screentone.
6. In AUTO mode, turn a page after the grey image comes. Look for ghosts.
   If there are no ghosts, try `c 0` (faster turn after a grey page).
7. Find the best `--gamma` value for your manga.

## 7. File format (.mgb)

See the top of `tools/manga_convert.py`. Short form: a 128-byte header,
then for each page the 16-grey image (259 200 bytes) and the 1-bit image (64 800 bytes),
in the display order (960 x 540). A 1 bit is a black pixel. Bit `x % 8` holds pixel `x`.
