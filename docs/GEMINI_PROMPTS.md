# Gemini prompts for the video animations

Video: "Getting the fastest smooth reading rate with LILYGO T5". See `VIDEO_PLAN.md`.

Gemini status (checked 2026-12-16): the Gemini app makes video with Gemini Omni 1.2 Flash.
A clip is 3 to 10 s (15 s on AI Ultra). You can add up to 5 reference images.
You can ask for audio. You can extend a clip by up to 10 s.
Sources: [Google Gemini help](https://support.google.com/gemini/answer/16126339),
[Magic Hour summary](https://magichour.ai/blog/can-gemini-make-videos).

## Rules for AI clips

1. Use AI clips only for explanations, intro and outro.
2. Do not use an AI clip to show the page-turn speed. Every speed clip must be a real recording of the board.
   An AI clip of the screen can show a wrong speed, and viewers will think that it is real.
3. Do not ask Gemini to write text, numbers or labels in the clip. AI text is often wrong.
   Add all text, numbers and timers in your video editor.
4. Ask for no audio. Put your own narration and music on the clips.
5. Use the same style block in each prompt, so that all clips look the same.
6. For clips that show the board, add your own board photo as a reference image.
7. Make each clip 8 s. Cut it to the length in `VIDEO_PLAN.md`.

## Style block (add to the end of each prompt)

> Style: clean technical explainer animation, 16:9 landscape, dark charcoal background,
> paper-white and ink-black elements with one teal accent colour, soft studio light,
> smooth slow camera motion, sharp focus, no text, no letters, no numbers, no logos,
> no people, no audio.

## Video prompts

| ID | Use at | Length |
|---|---|---|
| A1 | 0:00 hook, behind the title | 5 s |
| A2 | 0:20 refresh modes | 8 s |
| A3 | 0:40 round 1, byte order | 6 s |
| A4 | 1:00 round 2, pulse units | 6 s |
| A5 | 1:20 round 3, ghost text | 6 s |
| A6 | 1:20 round 3, balanced mode | 6 s |
| A7 | 1:40 round 4, pagination | 5 s |
| A8 | 2:28 outro | 8 s |

### A1: Intro, e-ink page comes alive

> Extreme macro shot of an e-paper display surface. Thousands of tiny black and white
> particles move and settle, and a clean page of dark text lines forms out of grey noise
> in one fast wave from top to bottom. The camera pulls back slowly to show a thin
> black e-reader on a wooden desk. *(style block)*

Reference image: your photo of the board (photo 1).

### A2: How e-ink makes a picture

> Cutaway animation of e-paper microcapsules seen from the side, in a row. Each capsule
> holds white particles and black particles. An electric pulse from below pulls black
> particles up in some capsules and white particles up in the others. Show a slow version
> with several flashing cycles, then a fast version with one short pulse. *(style block)*

Use: narration about full refresh (many flashes) and 1-bit mode (one short drive).

### A3: Byte-order bug, pixel blocks swap

> Top-down view of a grid of square pixel tiles that make a smooth curved shape. The
> tiles are in groups of eight. Each pair of neighbouring groups swaps places with a
> quick slide, and the shape breaks into a jagged broken pattern. Then the groups slide
> back to the correct places and the smooth shape returns. *(style block)*

### A4: Units trap, white pulse ten times stronger

> A balance scale made of brushed metal. On the left pan, one small black weight. On the
> right pan, a large white weight that is ten times bigger. The scale drops hard to the
> white side. Then the black weight grows and the white weight shrinks until the scale
> is level. *(style block)*

Add in the editor: `black: 0.1 us units`, `white: 1 us units`.

### A5: Ghost text

> Close-up of an e-paper page with lines of dark text shapes. A new page of text appears,
> but faint grey shapes of the old lines stay in the background like a shadow. The
> camera moves slowly across the page to show the faint ghost shapes. *(style block)*

Tip: the real photo `media/2026-12-16_1bit_ghost_and_footer_overlap.jpg` is better proof.
Use A5 only as a short lead-in.

### A6: Balanced mode, equal force

> Top-down view of a grid of pixels. In three quick pulses, some pixels go fully black
> and all other pixels go fully white at the same time, with equal force. Each pulse
> shows as a soft teal glow that moves across the grid from top to bottom, one row at a
> time. At the end, the grid shows clean black shapes on pure white with no grey.
> *(style block)*

### A7: Pagination, text flows to the next page

> Two blank paper pages side by side. Lines of dark text shapes fill the left page from
> the top. When the left page has eight lines, the next lines flow smoothly across to the
> right page and fill it from the top. *(style block)*

### A8: Outro, the finished reader in sunlight

> A thin e-reader lies face down on a wooden desk near a window, with a small square
> solar panel on its back in warm sunlight. The camera moves slowly around it, then it
> turns face up to show a page of dark text shapes on a white e-paper screen.
> *(style block)*

Reference images: photo 1 (board) and photo 2 (all parts). Note: the case is not designed yet.
If you want the outro to look like the real device, make this clip after the case is done.

## Image prompts

### Thumbnail background

> Product photo of a thin e-ink display board on a dark charcoal surface, screen on,
> showing very sharp dark text lines. On the left half, the same screen is blurred with
> motion streaks. On the right half, it is crisp. Strong side light, teal rim light,
> 16:9, empty space at the top for a large title, no text, no letters, no numbers.

Reference image: photo 1. Add `1953 ms → 169 ms` in the editor.

### Chapter cards (one image, use it 5 times)

> Minimal background for chapter titles: dark charcoal, a very fine grid of e-paper
> pixels in the corner, a thin teal line across the lower third, 16:9, no text.

Add `Round 1 / 5` to `Round 5 / 5` in the editor.

## How to use the prompts in Gemini

1. Open the Gemini app. Select the video tool.
2. Set the aspect ratio to 16:9 (landscape).
3. If the prompt has a reference image, add the photo first.
4. Paste the prompt and the style block.
5. Look at the result. If the motion is wrong, ask Gemini for one change in plain words,
   for example "make the pulse slower" or "remove the text".
6. Download the clip. Name it with its ID, for example `A3_byte_order.mp4`.
7. Put the clips in `build-journal/media/video/`.
