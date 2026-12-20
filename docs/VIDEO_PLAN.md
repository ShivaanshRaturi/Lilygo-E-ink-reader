# Video plan: Getting the fastest smooth reading rate with LILYGO T5

Length: 2:30 to 2:50. Format: 16:9, 1080p. Style: technical build video.
Source: `docs/JOURNAL.md`, entries of 2026-12-15 and 2026-12-16.
Code: `firmware/onebit_test/onebit_test.ino`.

The story in one line: a full refresh takes 1953 ms. After 5 test rounds,
a page turn takes 168.9 ms with dark, clean text. That is about 11 times faster.

## 1. Numbers to show (all from the journal)

| Item | Value |
|---|---|
| Full refresh, 16 grey | 1952.7 ms (0.51 updates each second) |
| Partial, 16 grey, no clear | 340.3 ms |
| Partial, 1-bit, 320 x 80 px box | 107.8 ms |
| First 1-bit full page turn (round 1) | 221 ms, text broken |
| Final page turn (balanced mode, `c 2`) | 168.9 ms, stable to 0.1 ms |
| Final full refresh | about 0.75 s (was 1.95 s) |
| Auto full refresh | after each 15 page turns |
| Speed gain | about 11 times |

## 2. Script, shot list and on-screen text

The narration has about 360 words. At 140 words each minute, it is about 2:35.

| Time | Picture (shot) | On-screen text | Narration |
|---|---|---|---|
| 0:00-0:08 | **Hook.** Split screen. Left: full refresh with black/white flashes. Right: final page turn. Start both at the same time. (Clip 5 + clip 9) | `1953 ms` vs `169 ms` | "Left: the normal e-ink refresh. Right: my page turn. Same board, same screen. Here is how I made it 11 times faster." |
| 0:08-0:20 | Board on the table. Slow pan over the parts. (Photo 1, photo 2) | `LILYGO T5 4.7"` / `ED047TC1, 960 x 540` / `ESP32 + PSRAM` | "This is the LILYGO T5, a 4.7 inch e-ink board. I am making a reader for science books. A reader must turn pages fast, and the text must stay clean." |
| 0:20-0:40 | Screen capture of the refresh test table. Then the Serial Monitor. (Clip 10) | Table from part 1, rows 1 to 3. Highlight `107.8 ms` | "First, I measured each refresh mode. A full refresh takes almost two seconds. Sixteen-grey partial updates take 340 milliseconds. One-bit mode, only black and white, takes 108 milliseconds for a small box. So I used one-bit mode for the full page." |
| 0:40-1:00 | **Round 1.** Photo: broken text. Zoom in on the swapped blocks. Then a code close-up of the byte swap. | `Round 1: text broken` / `Cause: library sends byte pairs in wrong order` / `Fix: swap each byte pair` | "Round one. The page turn took 221 milliseconds, but the text was broken into pieces. The library sends each pair of bytes in the wrong order, so blocks of 8 pixels swap. I swap each pair before I send it." |
| 1:00-1:20 | **Round 2.** Clip of old settings: light text. (Clip 7, first half) | `Round 2: text too light` / `white pulse: 1 µs units` / `black pulse: 0.1 µs units` | "Round two. Page one was dark, but the next pages were light. The trap: the white pulse is in 1-microsecond units, and the black pulse is in 0.1-microsecond units. White was 10 times stronger than black. Now black is 40 microseconds." |
| 1:20-1:40 | **Round 3.** Photo: ghost text. Then a simple animation: one pass, text pixels go black, other pixels go white. | `Round 3: ghost text` / `Fix: "balanced" mode` | "Round three. Old text stayed as a ghost. The white step was weaker than the black step. So I wrote my own row output. In each pass, text goes black and every other pixel goes white, with the same force." |
| 1:40-1:52 | **Round 4.** Photo: footer over the text. Then the fixed page. | `Round 4: footer over the text` / `Fix: 8 lines each page` | "Round four was easy. I put a full chapter on one page. Now the text wraps, 8 lines on each page." |
| 1:52-2:08 | **Round 5.** Photos: page 1 next to page 5. Then the final page. (Photos balanced_page_1 and _5, photo 8) | `Round 5: page 1 too dark, faint ghosts` / `Fix: 1-bit clear + 2 erase passes` | "Round five. Page one was darker than the rest, and faint ghosts stayed. The full refresh now uses the same one-bit drive, and two erase passes touch only the pixels that change." |
| 2:08-2:28 | **Result.** Five page turns at normal speed. Then one turn in slow motion. Serial Monitor with `168.9 ms`. (Clip 9, clip 6, photo 4) | `168.9 ms each page` / `stable to 0.1 ms` / `full refresh every 15 pages: 0.75 s` | "The result: 169 milliseconds for each page, the same every time. Every 15 pages, a full refresh clears the screen in under one second. The text stays dark and clean." |
| 2:28-2:42 | Close-up: old text next to final text. Then the board with the solar panel and parts. | `Next: SD card books, audio, solar power` | "Next, I will add books from the SD card, a speaker, a microphone and a solar panel on the back. The code is on GitHub. Thanks for watching." |
| 2:42-2:48 | End card. | Repository link. Title. | (no narration, music only) |

## 3. Clips and photos to record

Items 1 to 8 are from the journal list of 2026-12-16. Items 9 and 10 are new.

| No. | Type | What to record | Used at | Have it? |
|---|---|---|---|---|
| 1 | Photo | Board front and back, chip text readable | 0:08 | No |
| 2 | Photo | All parts on one table | 0:08, 2:28 | No |
| 3 | Photo | Arduino IDE Tools menu (board settings) | Optional | No |
| 4 | Photo or screen capture | Serial Monitor with the 168.9 ms result | 2:08 | No |
| 5 | Video, 10-15 s | Full 16-grey refresh (flashes), then 5 page turns in 1-bit mode | 0:00 | No |
| 6 | Video, 5 s | One page turn in slow motion (phone slow-motion mode) | 2:08 | No |
| 7 | Video, 10 s | Old settings (`c 0`, `p 50`): light and ghost text. Then final settings | 1:00 | No |
| 8 | Photo | Text close-up, old settings and final settings | 1:52, 2:28 | No |
| 9 | Video, 15 s | Final mode (`c 2`): 15 page turns, so the auto full refresh is in view | 0:00, 2:08 | No |
| 10 | Screen capture, 10 s | Serial Monitor while the refresh test runs | 0:20 | No |
| - | Photo | Round 1: broken text | 0:40 | Yes: `media/2026-12-16_1bit_garbled_byte_order.jpg` |
| - | Photo | Rounds 3-4: ghost text, footer over text | 1:20, 1:40 | Yes: `media/2026-12-16_1bit_ghost_and_footer_overlap.jpg` |
| - | Photos | Round 5: pages 1 to 5 | 1:52 | Yes: `media/2026-12-16_balanced_page_1.jpg` to `_5.jpg` |

### How to record

1. Put the phone on a stand. Keep the same position for all screen clips.
2. Use daylight from the side. Do not use light from the front, because the screen shows reflections.
3. Record at 1080p, 60 fps. Use 60 fps so that the page turn shows in more frames.
4. Keep your hand out of view. Use the serial commands or BUTTON_1 to turn the page.
5. For the split screen at 0:00, start both clips on the same frame in the editor.

## 4. Edit notes

- Show a timer in a corner during each page turn clip. Measure the frames in the editor:
  at 60 fps, 169 ms is about 10 frames, and 1953 ms is about 117 frames.
- Use one colour for "problem" text (red) and one colour for "fix" text (green).
- Keep each round to one problem, one cause and one fix on screen.
- Add a progress bar at the top: `Round 1 / 5` to `Round 5 / 5`.
- Music: low, with no words, so the narration stays clear.

## 5. Title, thumbnail and description

- Title: **Getting the fastest smooth reading rate with LILYGO T5**
- Thumbnail: the board with sharp text on screen. Large text: `1953 ms → 169 ms`.
- Description (start):
  "I made page turns on the LILYGO T5 4.7 inch e-ink board 11 times faster:
  from a 1.95 s full refresh to a 169 ms 1-bit page turn with clean text.
  5 test rounds: a library byte-order bug, a pulse unit trap, ghost text,
  pagination and the full refresh. Code and build journal: (repository link)."
- Chapters: 0:00 Before and after, 0:20 Refresh modes, 0:40 Round 1, 1:00 Round 2,
  1:20 Round 3, 1:40 Round 4, 1:52 Round 5, 2:08 Result, 2:28 Next steps.

## 6. Animations made with Gemini

The animation prompts are in `GEMINI_PROMPTS.md` (IDs A1 to A8, a thumbnail and chapter cards).
Use AI clips only to explain. Every clip that shows the page-turn speed must be a real recording.

| ID | Used at | What it explains |
|---|---|---|
| A1 | 0:00 | Intro: an e-ink page forms |
| A2 | 0:20 | How e-ink particles move: full refresh against 1-bit drive |
| A3 | 0:40 | Round 1: 8-pixel blocks swap |
| A4 | 1:00 | Round 2: white pulse 10 times stronger than black |
| A5, A6 | 1:20 | Round 3: ghost text, then balanced mode |
| A7 | 1:40 | Round 4: text flows to the next page |
| A8 | 2:28 | Outro: the reader with the solar panel |
