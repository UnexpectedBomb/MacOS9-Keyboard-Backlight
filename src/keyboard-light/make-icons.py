#!/usr/bin/env python3
"""make-icons.py -- Keyboard Light's two popup icons, drawn here and written as Rez data. Written 2026-12-17 (run 43).

OS 9's level popup shows a low icon on the left and a high one on the right (brightness: a small and a big sun,
'cicn' -20013 and -20012 of the 9.2.2 System). Keyboard Light's pair is a keyboard with a
light rising over it: dim (a small half sun, three short rays) and bright (a big half sun, five long rays), in the
style of Apple's suns: black strokes with a white highlight above and to the left and a 0x888888 shadow below and to
the right, a yellow fill with a pale highlight. Every color is in the Mac's standard 8-bit palette, so 'icl8'
reproduces it exactly; 'ICN#' carries the 1-bit icon and its mask.

    python3 -I make-icons.py                 writes kbdlight_icons.r (committed; the build reads it)
    python3 -I make-icons.py --png out.png   also a preview: the pair at 4x, beside Apple's suns if --system names
                                             a System resource fork (they are not copied into anything)
    python3 -I make-icons.py --pict DIR      also each icon and its mask as a 32 x 32 PICT file in DIR (32-bit color,
                                             every pixel one of the standard 256): the Finder icon was drawn from
                                             them in Iconographer (2026-12-17)
"""
import argparse
import math
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))

BLACK, WHITE, SHADOW = (0x00, 0x00, 0x00), (0xFF, 0xFF, 0xFF), (0x88, 0x88, 0x88)
YELLOW, PALE, ORANGE = (0xFF, 0xFF, 0x00), (0xFF, 0xFF, 0xCC), (0xFF, 0x99, 0x00)
BODY, KEY = (0xDD, 0xDD, 0xDD), (0x88, 0x88, 0x88)


def mac_palette():
    """The standard 8-bit system palette ('clut' 8): the 6x6x6 cube from white down (black left out), then ramps of
    red, green, blue and grey, then black."""
    steps = (0xFF, 0xCC, 0x99, 0x66, 0x33, 0x00)
    pal = [(r, g, b) for r in steps for g in steps for b in steps][:215]
    ramp = (0xEE, 0xDD, 0xBB, 0xAA, 0x88, 0x77, 0x55, 0x44, 0x22, 0x11)
    pal += [(v, 0, 0) for v in ramp] + [(0, v, 0) for v in ramp] + [(0, 0, v) for v in ramp]
    pal += [(v, v, v) for v in ramp] + [(0, 0, 0)]
    assert len(pal) == 256
    return pal


class Icon:
    def __init__(self):
        self.px = [[None] * 32 for _ in range(32)]
        self.stroke = set()

    def put(self, x, y, c, stroke=False):
        if 0 <= x < 32 and 0 <= y < 32:
            self.px[y][x] = c
            if stroke:
                self.stroke.add((x, y))
            else:
                self.stroke.discard((x, y))

    def get(self, x, y):
        return self.px[y][x] if 0 <= x < 32 and 0 <= y < 32 else None

    def etch(self):
        """Apple's emboss: white where a stroke's upper or left neighbour is empty, grey where its lower or right
        neighbour is."""
        for (x, y) in sorted(self.stroke):
            for dx, dy, c in ((-1, 0, WHITE), (0, -1, WHITE), (1, 0, SHADOW), (0, 1, SHADOW)):
                if self.get(x + dx, y + dy) is None and 0 <= x + dx < 32 and 0 <= y + dy < 32:
                    self.px[y + dy][x + dx] = c


def keyboard(ic, top, bottom, top_l, top_r, bot_l, bot_r):
    """A keyboard in perspective: a trapezoid, its far (top) edge narrower than its near (bottom) edge, outlined, with
    rows of keys that widen toward the viewer and a space bar in the nearest row."""
    rows = bottom - top
    span = {}
    for y in range(top, bottom + 1):
        t = (y - top) / rows
        span[y] = (int(round(top_l + (bot_l - top_l) * t)), int(round(top_r + (bot_r - top_r) * t)))
    for y in range(top, bottom + 1):
        l, r = span[y]
        for x in range(l, r + 1):
            edge = y in (top, bottom) or x in (l, r)
            ic.put(x, y, BLACK if edge else BODY, stroke=edge)
    key_rows = [top + 2, top + 4, top + 6]
    for k, y in enumerate(key_rows):
        if y >= bottom:
            continue
        l, r = span[y]
        l, r = l + 2, r - 2
        if k == len(key_rows) - 1:                          # the nearest row: short keys either side of a space bar
            mid = (l + r) // 2
            for x in range(l, r + 1):
                if x in (l + 2, mid - 5, mid + 5, r - 2):
                    continue
                ic.put(x, y, KEY)
            continue
        step = 3
        for x in range(l + (k % 2), r, step):
            ic.put(x, y, KEY)
            if x + 1 <= r:
                ic.put(x + 1, y, KEY)


def half_sun(ic, cx, cy, r, horizon, big):
    """A disc of radius r centred on (cx, cy), drawn only above the horizon row (it rises from behind the keyboard):
    black outline, yellow fill, a pale highlight up and to the left, orange along the lower right (the big one)."""
    inside = set()
    for y in range(32):
        for x in range(32):
            if y < horizon and (x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2 <= r * r:
                inside.add((x, y))
    rim = set()
    for (x, y) in inside:
        if any((x + dx, y + dy) not in inside and y + dy < horizon for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1))):
            rim.add((x, y))
    for (x, y) in inside:
        if (x, y) in rim:
            ic.put(x, y, BLACK, stroke=True)
            continue
        u = x + 0.5 - cx
        near = {(x + dx, y + dy) for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1))} & rim
        upper_left = any(nx < x or ny < y for nx, ny in near) and u < 0.35 * r
        lower_right = any(nx > x for nx, ny in near) and u > 0
        if near and upper_left:
            c = PALE                                         # Apple's inner highlight, up and to the left
        elif big and near and lower_right:
            c = ORANGE                                       # Apple's big sun: a thin orange rim, lower right
        else:
            c = YELLOW
        ic.put(x, y, c)


def ray(ic, cx, cy, ang, r0, r1):
    """A straight ray, black, from radius r0 to r1 at angle ang (degrees, 0 = right, 90 = up)."""
    a = math.radians(ang)
    n = int(round((r1 - r0) * 2)) + 1
    for i in range(n):
        t = r0 + (r1 - r0) * i / max(n - 1, 1)
        x, y = int(math.floor(cx + t * math.cos(a))), int(math.floor(cy - t * math.sin(a)))
        if ic.get(x, y) is None or ic.get(x, y) in (WHITE, SHADOW):
            ic.put(x, y, BLACK, stroke=True)


def make(big):
    ic = Icon()
    horizon = 20                                   # the keyboard's far edge: the light rises from behind it
    keyboard(ic, horizon, 28, 7, 24, 2, 29)
    cx, cy = 16.0, float(horizon)
    if big:
        half_sun(ic, cx, cy, 7.0, horizon, True)
        for ang in (10, 50, 90, 130, 170):
            ray(ic, cx, cy, ang, 9.5, 15.0)
    else:
        half_sun(ic, cx, cy, 4.6, horizon, False)
        for ang in (35, 90, 145):
            ray(ic, cx, cy, ang, 6.5, 9.5)
    ic.etch()
    return ic


def icl8(ic, pal):
    idx = {c: i for i, c in enumerate(pal)}
    out = bytearray()
    for y in range(32):
        for x in range(32):
            c = ic.px[y][x]
            out.append(0 if c is None else idx[c])     # 0 = white; the mask hides it
    return bytes(out)


def icn_sharp(ic):
    """'ICN#': the 1-bit icon (dark pixels black) then the mask (every pixel drawn), 128 bytes each."""
    icon, mask = bytearray(128), bytearray(128)
    for y in range(32):
        for x in range(32):
            c = ic.px[y][x]
            if c is None:
                continue
            mask[y * 4 + x // 8] |= 0x80 >> (x % 8)
            if sum(c) / 3 < 0x99 or c == ORANGE:
                icon[y * 4 + x // 8] |= 0x80 >> (x % 8)
    return bytes(icon + mask)


def rez_data(rtype, rid, name, data):
    lines = ["data '%s' (%d, \"%s\") {" % (rtype, rid, name)]     # not purgeable: copied once, at start-up
    for i in range(0, len(data), 16):
        lines.append('\t$"%s"' % data[i:i + 16].hex().upper())
    lines.append("};")
    return "\n".join(lines)


def png(path, rows):
    h, w = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(v for px in r for v in px) for r in rows)

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def packbits(data):
    """QuickDraw's PackBits, which a PICT's PackBitsRect applies to every row of 8 bytes or more: a run of 2 to 128
    equal bytes is (1 - n) and the byte; up to 128 other bytes are (n - 1) and the bytes."""
    out, i, n = bytearray(), 0, len(data)
    while i < n:
        run = 1
        while i + run < n and run < 128 and data[i + run] == data[i]:
            run += 1
        if run >= 2:
            out += bytes(((1 - run) & 0xFF, data[i]))
            i += run
            continue
        lit = i
        while i < n and i - lit < 128 and not (i + 1 < n and data[i + 1] == data[i]):
            i += 1
        out += bytes((i - lit - 1,)) + data[lit:i]
    return bytes(out)


def pict(path, pixels, pal, w=32, h=32):
    """A PICT 2 file of pixels (indices into pal) in 32-bit direct color: the 512-byte file header, the extended
    version 2 header, a clip, one DirectBitsRect whose rows are packed a component at a time (packType 4: the row's
    reds, greens, then blues, through PackBits), the end. A screenshot OS 9 wrote packs its rows the same way, but
    draws them through a region (DirectBitsRgn, 0x009B) where this uses the plain rectangle (0x009A). Direct color,
    not an 8-bit PackBitsRect with a color table: macOS's own PICT reader (sips) drew nothing at all from the first
    files, which were that kind, so it could not serve as a second check of them. Written to a temporary file, then
    renamed."""
    def rect(t, l, b, r):
        return struct.pack(">hhhh", t, l, b, r)
    rowbytes = w * 4                                                    # 4 bytes a pixel; <= 250, so 1-byte counts
    pic = bytearray(struct.pack(">H", 0) + rect(0, 0, h, w))            # picSize (set at the end), picFrame
    pic += struct.pack(">HH", 0x0011, 0x02FF)                           # VersionOp: version 2
    pic += struct.pack(">H", 0x0C00) + struct.pack(">hhII", -2, 0, 72 << 16, 72 << 16) + rect(0, 0, h, w) + bytes(4)
    pic += struct.pack(">H", 0x001E)                                    # DefHilite
    pic += struct.pack(">HH", 0x0001, 10) + rect(0, 0, h, w)            # Clip: the frame
    pic += struct.pack(">HI", 0x009A, 0x000000FF)                       # DirectBitsRect; baseAddr as QuickDraw writes
    pic += struct.pack(">H", 0x8000 | rowbytes) + rect(0, 0, h, w)      # a PixMap: RGBDirect, 32 bits, 3 x 8
    pic += struct.pack(">hhIIIhhhhIII", 0, 4, 0, 72 << 16, 72 << 16, 16, 32, 3, 8, 0, 0, 0)
    pic += rect(0, 0, h, w) + rect(0, 0, h, w) + struct.pack(">H", 0)   # srcRect, dstRect, srcCopy
    for y in range(h):
        rgb = [pal[i] for i in pixels[y * w:(y + 1) * w]]
        packed = packbits(bytes(c[0] for c in rgb) + bytes(c[1] for c in rgb) + bytes(c[2] for c in rgb))
        pic += (struct.pack(">H", len(packed)) if rowbytes > 250 else bytes((len(packed),))) + packed
    if len(pic) % 2:
        pic += b"\x00"                                                  # every opcode starts on an even offset
    pic += struct.pack(">H", 0x00FF)                                    # OpEndPic
    struct.pack_into(">H", pic, 0, len(pic) & 0xFFFF)
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(bytes(512) + bytes(pic))
    os.replace(tmp, path)


def preview(path, icons, system):
    """Each icon at 4x on Platinum grey; Apple's suns first when a System resource fork is given."""
    cells = []
    if system:
        sys.path.insert(0, os.path.dirname(os.path.abspath(system)))
        import macresources
        res = {(r.type, r.id): r for r in macresources.parse_file(open(system, "rb").read())}
        for rid in (-20013, -20012):
            cells.append(cicn_pixels(res[(b"cicn", rid)].data))
    cells += [ic.px for ic in icons]
    s, cell = 4, 32 * 4 + 16
    grey = (0xDD, 0xDD, 0xDD)
    rows = [[grey] * (cell * len(cells)) for _ in range(cell)]
    for k, px in enumerate(cells):
        for y in range(32):
            for x in range(32):
                c = px[y][x]
                if c is None:
                    continue
                for dy in range(s):
                    for dx in range(s):
                        rows[8 + y * s + dy][k * cell + 8 + x * s + dx] = c
    png(path, rows)


def cicn_pixels(data):
    pm = data[:50]
    rowb = struct.unpack(">H", pm[4:6])[0] & 0x3FFF
    top, left, bottom, right = struct.unpack(">4h", pm[6:14])
    psize = struct.unpack(">H", pm[32:34])[0]
    mrow = struct.unpack(">H", data[54:56])[0]
    mt, _, mb, _ = struct.unpack(">4h", data[56:64])
    brow = struct.unpack(">H", data[68:70])[0]
    h, w = bottom - top, right - left
    p = 82
    mask = data[p:p + mrow * (mb - mt)]
    p += mrow * (mb - mt) + brow * (mb - mt)
    _, flags, n = struct.unpack(">IHH", data[p:p + 8])
    p += 8
    ctab = {}
    for i in range(n + 1):
        v, r, g, b = struct.unpack(">4H", data[p:p + 8])
        ctab[i if (flags & 0x8000) else v] = (r >> 8, g >> 8, b >> 8)
        p += 8
    pix = data[p:p + rowb * h]
    out = []
    for y in range(h):
        row = []
        for x in range(w):
            if not ((mask[y * mrow + x // 8] >> (7 - x % 8)) & 1):
                row.append(None)
                continue
            bit = x * psize
            row.append(ctab.get((pix[y * rowb + bit // 8] >> (8 - psize - bit % 8)) & ((1 << psize) - 1)))
        out.append(row)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png")
    ap.add_argument("--system")
    ap.add_argument("--pict", metavar="DIR", help="also each icon and its mask as a 32 x 32 PICT file in DIR")
    a = ap.parse_args()
    pal = mac_palette()
    low, high = make(False), make(True)
    for ic in (low, high):
        for row in ic.px:
            for c in row:
                if c is not None and c not in pal:
                    sys.exit("a color outside the standard palette: %r" % (c,))
    parts = ["/* kbdlight_icons.r -- WRITTEN BY make-icons.py: edit that, not this. Keyboard Light's popup icons:",
             " * 128 = dim (the left of the popup), 129 = bright (the right). 'icl8' in the standard 8-bit palette, and",
             " * 'ICN#' (the 1-bit icon, then the mask). Loaded once at start-up into the system heap. */", ""]
    for rid, name, ic in ((128, "dim", low), (129, "bright", high)):
        parts.append(rez_data("icl8", rid, name, icl8(ic, pal)))
        parts.append(rez_data("ICN#", rid, name, icn_sharp(ic)))
        parts.append("")
    tmp = os.path.join(HERE, ".kbdlight_icons.r.tmp")
    with open(tmp, "w", encoding="utf-8") as f:
        f.write("\n".join(parts))
    os.replace(tmp, os.path.join(HERE, "kbdlight_icons.r"))
    print("wrote kbdlight_icons.r")
    if a.png:
        preview(a.png, (low, high), a.system)
        print("wrote", a.png)
    if a.pict:
        # The icon exactly as 'icl8' has it (white where the mask is clear), and the mask (black where drawn): an
        # image's own white is not its background here (the etch's highlight), so the mask cannot be guessed from it.
        os.makedirs(a.pict, exist_ok=True)
        for name, ic in (("dim", low), ("bright", high)):
            pict(os.path.join(a.pict, "Keyboard Backlight %s.pict" % name), icl8(ic, pal), pal)
            pict(os.path.join(a.pict, "Keyboard Backlight %s mask.pict" % name),
                 bytes(255 if c is not None else 0 for row in ic.px for c in row), pal)
        print("wrote 4 PICT files in", a.pict)


if __name__ == "__main__":         # qemu-pict-check.py imports make() and icl8() for the pixels it looks for
    main()
