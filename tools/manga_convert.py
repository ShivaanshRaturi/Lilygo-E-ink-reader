#!/usr/bin/env python3
"""
Manga converter for the Lilygo E-ink reader (LILYGO T5 4.7 inch, ED047TC1, 960 x 540).

It converts a manga or comic into one .mgb file for the SD card.
Default layout: landscape screen (960 x 540) with two pages side by side, like an open book.
The cover and double-page spreads fill one screen alone.
Each screen is stored two times, already in display order:
  - 16-grey image (4 bit for each pixel, 259 200 bytes)  -> grey mode (good images, about 2 s)
  - 1-bit dithered image (1 bit for each pixel, 64 800 bytes) -> fast mode (about 170 ms)
The firmware copies these bytes directly to the display buffers. It does no image work.

Input: a folder of images, a .cbz or .zip file, or a .pdf file (needs "pip install pymupdf").
       For .cbr, extract the file to a folder first (for example with 7-Zip).

Examples:
  python manga_convert.py "My Manga Vol 1.cbz"          # landscape, two pages side by side
  python manga_convert.py "My Manga Vol 1.cbz" --single # landscape, one page on each screen
  python manga_convert.py pages_folder --title "My Manga 1" --out /Volumes/SDCARD/manga
  python manga_convert.py book.cbz --panels             # panel mode, portrait or landscape for each screen
  python manga_convert.py book.cbz --preview previews   # also writes PNG files to check the look

File format (.mgb), all numbers little-endian:
  offset 0   4 bytes  magic "MGB1"
  offset 4   u16      width in pixels (960)
  offset 6   u16      height in pixels (540)
  offset 8   u16      page count
  offset 10  u8       layout (0 = landscape, one page; 1 = portrait, rotated clockwise;
                      2 = portrait, counter-clockwise; 3 = landscape, two pages side by side;
                      4 = mixed, see the orientation table)
  offset 11  u8       flags (bit 0 = grey data, bit 1 = 1-bit data)
  offset 12  u32      page stride in bytes (grey size + 1-bit size)
  offset 16  u32      grey size (259 200)
  offset 20  u32      1-bit size (64 800)
  offset 24  u8       reading direction (0 = left to right, 1 = right to left)
  offset 28  u32      offset of the orientation table (0 = no table). Flag bit 2 is set when there is a table.
                      The table has one byte for each screen: 0 = landscape, 1 = portrait (clockwise),
                      2 = portrait (counter-clockwise). Layout byte = 4 (mixed) in this case.
  offset 32  64 bytes title, UTF-8, zero padded
  offset 128          page 0 (grey, then 1-bit), page 1, ...
  Grey : 2 pixels in each byte, even pixel in the low 4 bits. 0 = black, 15 = white.
  1-bit: 8 pixels in each byte, pixel x in bit (x % 8). 1 = black.
"""

import argparse
import io
import os
import re
import struct
import sys
import zipfile

try:
    from PIL import Image, ImageOps, ImageFilter
except ImportError:
    sys.exit("This script needs Pillow. Run: pip install pillow numpy")
try:
    import numpy as np
except ImportError:
    sys.exit("This script needs numpy. Run: pip install pillow numpy")

EPD_W, EPD_H = 960, 540
GREY_SIZE = EPD_W * EPD_H // 2
BITS_SIZE = EPD_W * EPD_H // 8
HEADER_SIZE = 128
IMAGE_EXT = (".jpg", ".jpeg", ".png", ".webp", ".bmp", ".gif", ".tif", ".tiff")


def natural_key(name):
    return [int(t) if t.isdigit() else t.lower() for t in re.split(r"(\d+)", name)]


# ---------- Read the pages ----------
def load_pages(src):
    """Yield (name, PIL image) for each page, in reading order."""
    low = src.lower()
    if os.path.isdir(src):
        names = []
        for root, _, files in os.walk(src):
            for f in files:
                if f.lower().endswith(IMAGE_EXT) and not f.startswith("."):
                    names.append(os.path.relpath(os.path.join(root, f), src))
        for n in sorted(names, key=natural_key):
            yield n, Image.open(os.path.join(src, n))
    elif low.endswith((".cbz", ".zip")):
        with zipfile.ZipFile(src) as z:
            names = [n for n in z.namelist()
                     if n.lower().endswith(IMAGE_EXT)
                     and not os.path.basename(n).startswith(".")
                     and "__MACOSX" not in n]
            for n in sorted(names, key=natural_key):
                yield n, Image.open(io.BytesIO(z.read(n)))
    elif low.endswith(".pdf"):
        try:
            import fitz  # pymupdf
        except ImportError:
            sys.exit("PDF input needs pymupdf. Run: pip install pymupdf")
        doc = fitz.open(src)
        for i, p in enumerate(doc):
            pix = p.get_pixmap(dpi=200, colorspace=fitz.csGRAY)
            yield "page %d" % (i + 1), Image.frombytes("L", (pix.width, pix.height), pix.samples)
    elif low.endswith(".cbr") or low.endswith(".rar"):
        sys.exit("CBR/RAR is not supported. Extract it to a folder first, then give the folder.")
    elif low.endswith(IMAGE_EXT):
        yield os.path.basename(src), Image.open(src)
    else:
        sys.exit("Unknown input: %s" % src)


# ---------- Image steps ----------
def trim_margins(img, threshold=235, keep=6):
    """Remove plain white borders around the art (more art on the small screen)."""
    a = np.asarray(img)
    dark = a < threshold
    rows = np.where(dark.mean(axis=1) > 0.002)[0]
    cols = np.where(dark.mean(axis=0) > 0.002)[0]
    if len(rows) < 10 or len(cols) < 10:
        return img
    t, b = max(rows[0] - keep, 0), min(rows[-1] + keep + 1, a.shape[0])
    l, r = max(cols[0] - keep, 0), min(cols[-1] + keep + 1, a.shape[1])
    if (b - t) < 0.5 * a.shape[0] or (r - l) < 0.5 * a.shape[1]:
        return img   # too much removed: maybe a mostly white page, keep it as it is
    return img.crop((l, t, r, b))


def fit(img, w, h):
    """Scale the page to fit in w x h, keep the aspect ratio, put white around it."""
    s = min(w / img.width, h / img.height)
    nw, nh = max(1, round(img.width * s)), max(1, round(img.height * s))
    img = img.resize((nw, nh), Image.LANCZOS)
    out = Image.new("L", (w, h), 255)
    out.paste(img, ((w - nw) // 2, (h - nh) // 2))
    return out


def tone(img, gamma, contrast_cut):
    if contrast_cut > 0:
        img = ImageOps.autocontrast(img, cutoff=contrast_cut)
    if abs(gamma - 1.0) > 1e-3:
        lut = [round(255 * ((i / 255.0) ** gamma)) for i in range(256)]
        img = img.point(lut)
    return img


def grey16_palette():
    pal = []
    for i in range(16):
        v = i * 17
        pal += [v, v, v]
    pal += [0, 0, 0] * (256 - 16)
    p = Image.new("P", (1, 1))
    p.putpalette(pal)
    return p


PAL16 = grey16_palette()


def to_grey4(img, dither):
    """Return (bytes for the display, 0..15 level array)."""
    if dither:
        q = img.convert("RGB").quantize(palette=PAL16, dither=Image.Dither.FLOYDSTEINBERG)
        lv = np.asarray(q, dtype=np.uint8)
    else:
        lv = ((np.asarray(img, dtype=np.uint16) * 15 + 127) // 255).astype(np.uint8)
    lv = lv.reshape(EPD_H, EPD_W)
    packed = (lv[:, 0::2] & 0x0F) | ((lv[:, 1::2] & 0x0F) << 4)   # even pixel in low bits
    return packed.astype(np.uint8).tobytes(), lv


def to_bits(img, dither, threshold=128):
    """Return (bytes for the display, bool array black)."""
    if dither:
        b = img.convert("1", dither=Image.Dither.FLOYDSTEINBERG)
        black = ~np.asarray(b, dtype=bool)
    else:
        black = np.asarray(img) < threshold
    black = black.reshape(EPD_H, EPD_W)
    packed = np.packbits(black, axis=1, bitorder="little")         # pixel x in bit (x % 8)
    return packed.tobytes(), black


def to_display(page, orientation):
    """Turn the page (in reading orientation) into the 960 x 540 display orientation."""
    if orientation == 1:
        return page.transpose(Image.ROTATE_270)    # clockwise
    if orientation == 2:
        return page.transpose(Image.ROTATE_90)     # counter-clockwise
    return page


def split_spreads(name, img, rtl):
    """A double page (wider than high) becomes two pages, in reading order."""
    if img.width <= img.height * 1.1:
        return [(name, img)]
    w = img.width // 2
    left = img.crop((0, 0, w, img.height))
    right = img.crop((w, 0, img.width, img.height))
    return [(name + " R", right), (name + " L", left)] if rtl else [(name + " L", left), (name + " R", right)]


# ---------- Panel mode: cut each page into screens along the white gaps between panels ----------
def _segments(profile, black, min_gap, min_len):
    """Content segments of a 1-D profile. Gaps shorter than min_gap do not split.
    A gap line is almost all white (white gutter: profile = ink part) or
    almost all deep black (black gutter: black = part darker than 50)."""
    ink = (profile > 0.004) & (black < 0.99)
    segs, start, gap = [], None, 0
    for i, v in enumerate(ink):
        if v:
            if start is None: start = i
            gap = 0
        elif start is not None:
            gap += 1
            if gap >= min_gap:
                segs.append((start, i - gap + 1)); start, gap = None, 0
    if start is not None: segs.append((start, len(ink) - gap))
    return [s for s in segs if s[1] - s[0] >= min_len]


def _xycut(ink, blk, x0, y0, x1, y1, rtl, horizontal, depth, out):
    """Recursive XY cut. Adds the panel boxes to out, in reading order."""
    H, W = ink.shape
    for axis in ((0, 1) if horizontal else (1, 0)):
        if axis == 0:   # cut into rows (top to bottom)
            prof = ink[y0:y1, x0:x1].mean(axis=1)
            bl = blk[y0:y1, x0:x1].mean(axis=1)
            segs = _segments(prof, bl, max(4, int(0.006 * H)), max(8, int(0.03 * H)))
            boxes = [(x0, y0 + a, x1, y0 + b) for a, b in segs]
        else:           # cut into columns (right to left for manga)
            prof = ink[y0:y1, x0:x1].mean(axis=0)
            bl = blk[y0:y1, x0:x1].mean(axis=0)
            segs = _segments(prof, bl, max(4, int(0.006 * W)), max(8, int(0.03 * W)))
            boxes = [(x0 + a, y0, x0 + b, y1) for a, b in segs]
            if rtl: boxes = boxes[::-1]
        if len(boxes) > 1 and depth < 6:
            for b in boxes:
                _xycut(ink, blk, *b, rtl, axis == 1, depth + 1, out)
            return
        if len(boxes) == 1:   # only white border removed: use the tighter box
            x0, y0, x1, y1 = boxes[0]
    out.append((x0, y0, x1, y1))


def panel_screens(img, rtl=True, zoom=2.5, sw=960, sh=540, auto_orient=False):
    """Return the crop boxes (x0, y0, x1, y1) of the screens for one page, in reading order.
    Panels next to each other are joined into one screen when the join is still
    shown big enough: at least 85 % of the size of the smallest panel alone,
    or at least <zoom> times the size of the full page on the screen."""
    a = np.asarray(img)
    ink = a < 200
    blk = a < 50
    H, W = ink.shape
    leaves = []
    _xycut(ink, blk, 0, 0, W, H, rtl, True, 0, leaves)
    if len(leaves) <= 1:
        return [(0, 0, W, H)]
    def scale(b):
        w, h = b[2] - b[0], b[3] - b[1]
        s = min(sw / w, sh / h)
        return max(s, min(sh / w, sw / h)) if auto_orient else s   # auto: best of landscape and portrait
    page_s = min(sw / W, sh / H)   # full page on the landscape screen (reference for zoom)
    union = lambda bs: (min(b[0] for b in bs), min(b[1] for b in bs), max(b[2] for b in bs), max(b[3] for b in bs))

    def overlaps_other(u, members):
        for k, b in enumerate(leaves):
            if k in members: continue
            ix = min(u[2], b[2]) - max(u[0], b[0]); iy = min(u[3], b[3]) - max(u[1], b[1])
            if ix > 0 and iy > 0 and ix * iy > 0.05 * (b[2] - b[0]) * (b[3] - b[1]):
                return True
        return False

    screens, i = [], 0
    while i < len(leaves):
        g = [i]
        j = i + 1
        while j < len(leaves):
            u = union([leaves[k] for k in g + [j]])
            if overlaps_other(u, g + [j]): break
            s_u = scale(u)
            s_min = min(min(scale(leaves[k]), 1.5 * page_s * zoom) for k in g + [j])
            if s_u >= 0.85 * s_min or s_u >= zoom * page_s:
                g.append(j); j += 1
            else:
                break
        u = union([leaves[k] for k in g])
        pad = max(4, int(0.004 * W))
        screens.append((max(u[0] - pad, 0), max(u[1] - pad, 0), min(u[2] + pad, W), min(u[3] + pad, H)))
        i = j
    return screens


def screens(pages, layout, rtl):
    """Group the pages into screens.
    layout "two"   : two portrait pages side by side on one landscape screen
                     (first page at the right for right-to-left manga).
                     A wide page (double-page spread) and the cover fill one screen alone.
    layout "single": one page on each screen."""
    if layout != "two":
        for name, p in pages:
            yield name, [p]
        return
    held = None
    first = True
    for name, p in pages:
        wide = p.width > p.height
        if first or wide:
            if held:
                yield held[0], [held[1]]
                held = None
            yield name, [p]
            first = False
            continue
        if held is None:
            held = (name, p)
        else:
            yield held[0] + " + " + name, [held[1], p]
            held = None
    if held:
        yield held[0], [held[1]]


def compose(parts, layout, rtl, orientation):
    """Make one image in reading orientation for the screen."""
    if orientation in (1, 2):
        return fit(parts[0], EPD_H, EPD_W)
    if len(parts) == 1:
        return fit(parts[0], EPD_W, EPD_H)
    half = EPD_W // 2
    a = fit(parts[0], half, EPD_H)
    b = fit(parts[1], half, EPD_H)
    a = a.crop((0, 0, half, EPD_H)); b = b.crop((0, 0, half, EPD_H))
    out = Image.new("L", (EPD_W, EPD_H), 255)
    # Push the two pages together at the middle (like an open book).
    def inner_shift(img, side):
        arr = np.asarray(img)
        cols = np.where((arr < 250).any(axis=0))[0]
        if len(cols) == 0:
            return img
        l, r = cols[0], cols[-1] + 1
        content = img.crop((l, 0, r, EPD_H))
        canvas = Image.new("L", (half, EPD_H), 255)
        canvas.paste(content, (half - (r - l), 0) if side == "left" else (0, 0))
        return canvas
    left, right = (b, a) if rtl else (a, b)
    out.paste(inner_shift(left, "left"), (0, 0))
    out.paste(inner_shift(right, "right"), (half, 0))
    return out


# ---------- Main ----------
def main():
    ap = argparse.ArgumentParser(description="Convert manga or comics to .mgb files for the Lilygo E-ink reader.")
    ap.add_argument("input", help="Folder of images, .cbz, .zip, .pdf or one image")
    ap.add_argument("--out", default=".", help="Output folder (for example the 'manga' folder on the SD card)")
    ap.add_argument("--title", help="Title shown on the reader (default: input name)")
    ap.add_argument("--single", action="store_true", help="Landscape: one page on each screen (default: two pages side by side)")
    ap.add_argument("--portrait", action="store_true", help="Portrait screen (540 x 960), one page on each screen")
    ap.add_argument("--rotate", choices=["cw", "ccw"], default="ccw", help="Portrait rotation (default ccw: read with the USB port at the bottom). Use cw if pages show upside down")
    ap.add_argument("--ltr", action="store_true", help="Left-to-right reading (comics). Default: right-to-left (manga)")
    ap.add_argument("--split", action="store_true", help="Split double pages into two pages")
    ap.add_argument("--no-trim", action="store_true", help="Keep the white page borders")
    ap.add_argument("--gamma", type=float, default=1.0, help="Above 1 = darker mid greys, below 1 = lighter (default 1.0)")
    ap.add_argument("--contrast", type=float, default=0.5, help="Autocontrast cut in percent (0 = off, default 0.5)")
    ap.add_argument("--sharpen", action="store_true", help="Make line art a little sharper")
    ap.add_argument("--no-dither", action="store_true", help="No dither for the grey image (bands, but no dots)")
    ap.add_argument("--threshold", action="store_true", help="1-bit image with a threshold, not dither (good for pure line art)")
    ap.add_argument("--panels", action="store_true", help="Panel mode: cut each page into screens along the gaps between panels (bigger art)")
    ap.add_argument("--zoom", type=float, default=2.5, help="Panel mode: join panels while they are at least this many times bigger than the full page (default 2.5)")
    ap.add_argument("--page-first", action="store_true", help="Panel mode: show the full page before its panels")
    ap.add_argument("--orient", choices=["auto", "landscape", "portrait"], default="auto",
                    help="Panel mode and --single: auto = portrait or landscape for each screen, the one that shows the art bigger (default)")
    ap.add_argument("--switch", type=float, default=1.15,
                    help="Auto orientation: change only when the other orientation is this many times bigger (default 1.15, fewer turns of the reader)")
    ap.add_argument("--preview", help="Folder for PNG previews of each screen (grey and 1-bit)")
    ap.add_argument("--max-pages", type=int, default=0, help="Only make the first N screens (for a test)")
    a = ap.parse_args()

    title = a.title or os.path.splitext(os.path.basename(os.path.normpath(a.input)))[0]
    if a.panels or a.single:
        layout = "single"
        orient = "portrait" if a.portrait else a.orient
        orientation = {"auto": 4, "landscape": 0, "portrait": 1 if a.rotate == "cw" else 2}[orient]
    elif a.portrait:
        orientation = 1 if a.rotate == "cw" else 2
        layout = "single"
    else:
        orientation = 0 if a.single else 3
        layout = "single" if a.single else "two"
    rtl = not a.ltr

    os.makedirs(a.out, exist_ok=True)
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
    safe = re.sub(r"[^A-Za-z0-9 _\-]+", "", title).strip() or "manga"
    out_path = os.path.join(a.out, safe[:40] + ".mgb")

    def prepared():
        for name, img in load_pages(a.input):
            img = ImageOps.exif_transpose(img).convert("L")
            parts = split_spreads(name, img, rtl) if a.split else [(name, img)]
            for pname, p in parts:
                p = p if a.no_trim else trim_margins(p)
                if not a.panels:
                    yield pname, p
                    continue
                boxes = panel_screens(p, rtl, a.zoom, auto_orient=(orientation == 4))
                if a.page_first and len(boxes) > 1:
                    yield pname + " (page)", p
                for k, b in enumerate(boxes):
                    yield "%s panel %d" % (pname, k + 1), p.crop(b)

    port_code = 1 if a.rotate == "cw" else 2
    orients = []
    prev = None

    def choose(img):
        # Portrait or landscape for this screen. Hysteresis: change only for a clear gain.
        nonlocal prev
        s_l = min(EPD_W / img.width, EPD_H / img.height)
        s_p = min(EPD_H / img.width, EPD_W / img.height)
        if prev is None:
            o = port_code if s_p > s_l else 0
        elif prev == 0:
            o = port_code if s_p > s_l * a.switch else 0
        else:
            o = 0 if s_l > s_p * a.switch else port_code
        prev = o
        return o

    count = 0
    with open(out_path, "wb") as f:
        f.write(b"\0" * HEADER_SIZE)
        for sname, parts in screens(prepared(), layout, rtl):
            o = choose(parts[0]) if orientation == 4 else orientation
            orients.append(o)
            p = compose(parts, layout, rtl, o)
            p = tone(p, a.gamma, a.contrast)
            if a.sharpen:
                p = p.filter(ImageFilter.UnsharpMask(radius=1.2, percent=60, threshold=2))
            d = to_display(p, o)
            grey, lv = to_grey4(d, not a.no_dither)
            bits, black = to_bits(d, not a.threshold)
            f.write(grey)
            f.write(bits)
            if a.preview:
                Image.fromarray((lv * 17).astype(np.uint8)).save(
                    os.path.join(a.preview, "%04d_grey.png" % (count + 1)))
                Image.fromarray(np.where(black, 0, 255).astype(np.uint8)).save(
                    os.path.join(a.preview, "%04d_1bit.png" % (count + 1)))
            count += 1
            print("screen %4d  %-9s %s" % (count, "portrait" if o in (1, 2) else "landscape", sname))
            if a.max_pages and count >= a.max_pages:
                break
        if count == 0:
            sys.exit("No pages found in %s" % a.input)
        if count > 65535:
            sys.exit("Too many pages")
        table_pos = 0
        if orientation == 4:
            table_pos = f.tell()
            f.write(bytes(orients))
        hdr = struct.pack("<4sHHHBBIIIB", b"MGB1", EPD_W, EPD_H, count, orientation,
                          0x07 if table_pos else 0x03,
                          GREY_SIZE + BITS_SIZE, GREY_SIZE, BITS_SIZE, 1 if rtl else 0)
        hdr = hdr.ljust(28, b"\0") + struct.pack("<I", table_pos)
        t = title.encode("utf-8")[:63]
        hdr = hdr.ljust(32, b"\0") + t.ljust(64, b"\0")
        f.seek(0)
        f.write(hdr.ljust(HEADER_SIZE, b"\0"))

    mb = os.path.getsize(out_path) / 1e6
    print("Wrote %s: %d screens, %.1f MB" % (out_path, count, mb))
    if orientation == 4:
        turns = sum(1 for i in range(1, len(orients)) if (orients[i] == 0) != (orients[i - 1] == 0))
        print("Portrait screens: %d, landscape screens: %d, orientation changes: %d"
              % (sum(1 for o in orients if o), sum(1 for o in orients if not o), turns))


if __name__ == "__main__":
    main()
