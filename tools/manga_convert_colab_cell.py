# ===== Manga converter for the Lilygo E-ink reader (one Colab cell) =====
# ---- Settings: change these ----
CBZ       = "/content/drive/MyDrive/My Manga 01.cbz"  # your CBZ file in Google Drive
TITLE     = "My Manga 1"                              # name in the reader menu
OUT       = "/content/drive/MyDrive/manga"            # output folder in Google Drive
TWO_PAGES = True    # True = two pages side by side (landscape). False = one page on each screen
RTL       = True    # True = manga (right to left). False = comics (left to right)
GAMMA     = 1.0     # above 1 = darker mid greys, below 1 = lighter
PANELS    = True    # True = cut pages along the panel gaps (bigger art). False = full pages
ZOOM      = 2.5     # panel mode: join panels while they show at least 2.5 times bigger than the full page
PAGE_FIRST = False  # panel mode: True = show the full page before its panels
ORIENT    = "auto"  # panel mode: "auto" = portrait or landscape for each screen (bigger art), or "landscape", "portrait"
ROTATE    = "ccw"   # portrait screens: "ccw" = read with the USB port at the bottom, "cw" = USB port at the top
SWITCH    = 1.15    # auto: change orientation only when the other one is 1.15 times bigger (fewer turns of the reader)
MAX       = 0       # 0 = all screens. 10 = only 10 screens, for a test
PREVIEW   = 6       # number of screens to show at the end

import io, os, re, struct, zipfile
import numpy as np
from PIL import Image, ImageOps
from IPython.display import display

if not os.path.exists("/content/drive/MyDrive"):
    from google.colab import drive
    drive.mount("/content/drive")

W, H = 960, 540
GREY, BITS = W * H // 2, W * H // 8
EXT = (".jpg", ".jpeg", ".png", ".webp", ".bmp", ".gif")
key = lambda n: [int(t) if t.isdigit() else t.lower() for t in re.split(r"(\d+)", n)]

def trim(img, thr=235, keep=6):
    a = np.asarray(img) < thr
    rows = np.where(a.mean(axis=1) > 0.002)[0]; cols = np.where(a.mean(axis=0) > 0.002)[0]
    if len(rows) < 10 or len(cols) < 10: return img
    t, b = max(rows[0] - keep, 0), min(rows[-1] + keep + 1, a.shape[0])
    l, r = max(cols[0] - keep, 0), min(cols[-1] + keep + 1, a.shape[1])
    if (b - t) < 0.5 * a.shape[0] or (r - l) < 0.5 * a.shape[1]: return img
    return img.crop((l, t, r, b))

def fit(img, w, h):
    s = min(w / img.width, h / img.height)
    nw, nh = max(1, round(img.width * s)), max(1, round(img.height * s))
    out = Image.new("L", (w, h), 255)
    out.paste(img.resize((nw, nh), Image.LANCZOS), ((w - nw) // 2, (h - nh) // 2))
    return out

def to_middle(img, side, half):
    arr = np.asarray(img); cols = np.where((arr < 250).any(axis=0))[0]
    if len(cols) == 0: return img
    l, r = cols[0], cols[-1] + 1
    c = Image.new("L", (half, H), 255)
    c.paste(img.crop((l, 0, r, H)), (half - (r - l), 0) if side == "left" else (0, 0))
    return c

def compose(parts, o=0):
    if o: return fit(parts[0], H, W).transpose(Image.ROTATE_270 if o == 1 else Image.ROTATE_90)   # portrait
    if len(parts) == 1: return fit(parts[0], W, H)
    half = W // 2
    a, b = fit(parts[0], half, H), fit(parts[1], half, H)
    left, right = (b, a) if RTL else (a, b)
    out = Image.new("L", (W, H), 255)
    out.paste(to_middle(left, "left", half), (0, 0))
    out.paste(to_middle(right, "right", half), (half, 0))
    return out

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


def screens(pages):
    held, first = None, True
    for p in pages:
        if not TWO_PAGES or PANELS: yield [p]; continue
        if first or p.width > p.height:            # cover or double-page spread: alone
            if held: yield [held]; held = None
            yield [p]; first = False; continue
        if held is None: held = p
        else: yield [held, p]; held = None
    if held: yield [held]

pal = Image.new("P", (1, 1))
pal.putpalette(sum([[i * 17] * 3 for i in range(16)], []) + [0] * 3 * 240)
lut = [round(255 * ((i / 255.0) ** GAMMA)) for i in range(256)]

def pages(z):
    names = sorted([n for n in z.namelist() if n.lower().endswith(EXT)
                    and "__MACOSX" not in n and not os.path.basename(n).startswith(".")], key=key)
    for n in names:
        p = trim(ImageOps.exif_transpose(Image.open(io.BytesIO(z.read(n)))).convert("L"))
        if not PANELS:
            yield p; continue
        boxes = panel_screens(p, RTL, ZOOM, auto_orient=(ORIENT == "auto"))
        if PAGE_FIRST and len(boxes) > 1: yield p
        for b in boxes: yield p.crop(b)

os.makedirs(OUT, exist_ok=True)
path = os.path.join(OUT, (re.sub(r"[^A-Za-z0-9 _\-]+", "", TITLE).strip() or "manga")[:40] + ".mgb")
shown, count, orients, prev = [], 0, [], None
PORT = 1 if ROTATE == "cw" else 2   # orientation code of a portrait screen
MIXED = PANELS and ORIENT == "auto"

def choose(img):
    global prev
    if not PANELS or ORIENT == "landscape": return 0
    if ORIENT == "portrait": return PORT
    s_l = min(W / img.width, H / img.height); s_p = min(H / img.width, W / img.height)
    if prev is None: o = PORT if s_p > s_l else 0
    elif prev == 0:  o = PORT if s_p > s_l * SWITCH else 0
    else:            o = 0 if s_l > s_p * SWITCH else PORT
    prev = o
    return o

with zipfile.ZipFile(CBZ) as z, open(path, "wb") as f:
    f.write(b"\0" * 128)
    for parts in screens(pages(z)):
        o = choose(parts[0]); orients.append(o)
        img = ImageOps.autocontrast(compose(parts, o), cutoff=0.5).point(lut)
        lv = np.asarray(img.convert("RGB").quantize(palette=pal, dither=Image.Dither.FLOYDSTEINBERG), dtype=np.uint8)
        f.write(((lv[:, 0::2] & 15) | ((lv[:, 1::2] & 15) << 4)).astype(np.uint8).tobytes())   # 16 grey
        black = ~np.asarray(img.convert("1", dither=Image.Dither.FLOYDSTEINBERG), dtype=bool)
        f.write(np.packbits(black, axis=1, bitorder="little").tobytes())                         # 1-bit
        count += 1
        if len(shown) < PREVIEW: shown.append(Image.fromarray((lv * 17).astype(np.uint8)))
        if count % 10 == 0: print("screen", count)
        if MAX and count >= MAX: break
    table = 0
    if MIXED: table = f.tell(); f.write(bytes(orients))
    layout = 4 if MIXED else (PORT if (PANELS and ORIENT == "portrait") else (3 if (TWO_PAGES and not PANELS) else 0))
    hdr = struct.pack("<4sHHHBBIIIB", b"MGB1", W, H, count, layout, 7 if table else 3,
                      GREY + BITS, GREY, BITS, 1 if RTL else 0).ljust(28, b"\0") + struct.pack("<I", table)
    f.seek(0)
    f.write((hdr.ljust(32, b"\0") + TITLE.encode("utf-8")[:63].ljust(64, b"\0")).ljust(128, b"\0"))

print("Done: %s  (%d screens, %.1f MB, %d portrait)" % (path, count, os.path.getsize(path) / 1e6, sum(1 for o in orients if o)))
for im in shown: display(im)
