#!/usr/bin/env python3
"""Draw the Cutefish Study app icon: a small pixel-art owl reading a book.

The sprite is painted on a 32x32 grid and scaled with crisp pixels to a
192x192 rounded tile, centred on a 256x256 canvas with a 32 px transparent
margin on every side, so it does not look bigger than the Aeri (ytm-rs) icon
in the dock.
Run:  python3 make_icon.py   (writes cutefish-study.png next to this file)
"""
import math
import struct
import sys
import zlib
from pathlib import Path

N = 32
S = 6  # scale factor; the pixel art stays crisp (6 px per sprite pixel)
TILE = N * S  # painted tile, 192 px
SIZE = 256  # canvas; the tile sits centred with a transparent margin
OFFSET = (SIZE - TILE) // 2  # 32 px transparent margin on every side
RADIUS = 44  # corner radius of the rounded tile, in pixels

BG = (255, 255, 255)
OUTLINE = (27, 36, 56)
BLUE = (47, 124, 246)
BLUE_DARK = (26, 95, 208)
BLUE_LIGHT = (110, 168, 255)
BELLY = (220, 233, 255)
WHITE = (255, 255, 255)
PUPIL = (27, 36, 56)
BEAK = (255, 176, 58)
BEAK_DARK = (232, 140, 34)
PAGE_LINE = (190, 203, 224)


class Grid:
    def __init__(self):
        self.px = [[None] * N for _ in range(N)]

    def set(self, x, y, c):
        if 0 <= x < N and 0 <= y < N:
            self.px[y][x] = c

    def get(self, x, y):
        if 0 <= x < N and 0 <= y < N:
            return self.px[y][x]
        return None

    def ellipse(self, cx, cy, rx, ry, c, only_on=False):
        for y in range(N):
            for x in range(N):
                if ((x + 0.5 - cx) / rx) ** 2 + ((y + 0.5 - cy) / ry) ** 2 <= 1.0:
                    if only_on and self.get(x, y) is None:
                        continue
                    self.set(x, y, c)

    def polygon(self, pts, c, only_on=False):
        for y in range(N):
            for x in range(N):
                px, py = x + 0.5, y + 0.5
                inside = False
                j = len(pts) - 1
                for i in range(len(pts)):
                    xi, yi = pts[i]
                    xj, yj = pts[j]
                    if (yi > py) != (yj > py) and px < (xj - xi) * (py - yi) / (yj - yi) + xi:
                        inside = not inside
                    j = i
                if inside and not (only_on and self.get(x, y) is None):
                    self.set(x, y, c)

    def hline(self, x0, x1, y, c):
        for x in range(x0, x1 + 1):
            self.set(x, y, c)

    def outline(self, c):
        add = []
        for y in range(N):
            for x in range(N):
                if self.px[y][x] is not None:
                    continue
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < N and 0 <= ny < N and self.px[ny][nx] is not None:
                        add.append((x, y))
                        break
        for x, y in add:
            self.set(x, y, c)


def build():
    g = Grid()
    # Ear tufts first so the head sits on top of them.
    g.polygon([(7.6, 9.0), (9.2, 1.8), (14.0, 6.2)], BLUE)
    g.polygon([(24.4, 9.0), (22.8, 1.8), (18.0, 6.2)], BLUE)
    g.polygon([(8.9, 7.4), (9.7, 3.6), (12.2, 6.2)], BLUE_LIGHT)
    g.polygon([(23.1, 7.4), (22.3, 3.6), (19.8, 6.2)], BLUE_LIGHT)
    # Round body / head.
    g.ellipse(15.5, 14.2, 11.0, 11.6, BLUE)
    # Pale belly.
    g.ellipse(15.5, 20.6, 6.6, 5.2, BELLY)
    # Eyes: two clean, even ovals. The dark ring, the white, and a round pupil
    # that looks down at the book. Both sides are exact mirror images.
    g.ellipse(10.6, 12.6, 3.9, 4.1, OUTLINE)
    g.ellipse(20.4, 12.6, 3.9, 4.1, OUTLINE)
    g.ellipse(10.6, 12.6, 3.1, 3.3, WHITE)
    g.ellipse(20.4, 12.6, 3.1, 3.3, WHITE)
    g.ellipse(11.1, 13.9, 1.3, 1.4, PUPIL)
    g.ellipse(19.9, 13.9, 1.3, 1.4, PUPIL)
    # Beak.
    g.polygon([(15.5, 14.0), (13.8, 15.9), (17.2, 15.9)], BEAK)
    g.polygon([(15.5, 15.0), (14.6, 16.4), (16.4, 16.4)], BEAK_DARK)
    # Book: blue cover, then white pages, spine in the middle.
    g.polygon([(4.4, 20.6), (15.9, 22.4), (15.9, 30.4), (4.0, 28.4)], BLUE_DARK)
    g.polygon([(27.6, 20.6), (16.1, 22.4), (16.1, 30.4), (28.0, 28.4)], BLUE_DARK)
    g.polygon([(5.0, 20.2), (15.5, 21.9), (15.5, 28.8), (4.7, 27.0)], WHITE)
    g.polygon([(27.0, 20.2), (16.5, 21.9), (16.5, 28.8), (27.3, 27.0)], WHITE)
    for y in range(22, 29):
        g.set(15, y, PAGE_LINE)
        g.set(16, y, PAGE_LINE)
    # A few text lines on the pages.
    for (x0, x1, y) in ((7, 12, 23), (8, 12, 25), (19, 24, 23), (19, 23, 25)):
        g.hline(x0, x1, y, PAGE_LINE)
    g.outline(OUTLINE)
    return g


def inside_rounded(x, y, size, radius):
    """True when the pixel centre (x, y) is inside a rounded square."""
    px, py = x + 0.5, y + 0.5
    cx = min(max(px, radius), size - radius)
    cy = min(max(py, radius), size - radius)
    dx, dy = px - cx, py - cy
    if dx == 0 or dy == 0:
        return True
    return dx * dx + dy * dy <= radius * radius


def coverage(x, y, size=TILE, radius=RADIUS, sub=4):
    """Anti-aliased coverage of a rounded square at pixel (x, y)."""
    hits = 0
    for j in range(sub):
        for i in range(sub):
            if inside_rounded(x + (i + 0.5) / sub, y + (j + 0.5) / sub, size, radius):
                hits += 1
    return hits / float(sub * sub)


def tile_color(y):
    t = y / float(TILE - 1)
    # A very light top-to-bottom tint so the tile is not dead flat white.
    return (int(255 - 6 * t), int(255 - 4 * t), int(255 - 1 * t))


def write_png(path, grid):
    w = h = SIZE
    mask = [[coverage(x, y) for x in range(TILE)] for y in range(TILE)]
    rows = []
    for y in range(h):
        row = bytearray([0])
        for x in range(w):
            tx, ty = x - OFFSET, y - OFFSET
            if tx < 0 or ty < 0 or tx >= TILE or ty >= TILE:
                row += bytes((0, 0, 0, 0))
                continue
            cov = mask[ty][tx]
            if cov <= 0.0:
                row += bytes((0, 0, 0, 0))
                continue
            c = grid.px[ty // S][tx // S] or tile_color(ty)
            # A hairline rim just inside the tile edge keeps the tile crisp.
            inner = 0.0
            if cov < 1.0 or (tx + 2 < TILE and mask[ty][tx + 2] < 1.0) or (ty + 2 < TILE and mask[ty + 2][tx] < 1.0):
                inner = 0.10
            elif tx >= 1 and ty >= 1 and (mask[ty][tx - 1] < 1.0 or mask[ty - 1][tx] < 1.0):
                inner = 0.05
            r = c[0] * (1 - inner) + 170 * inner
            gch = c[1] * (1 - inner) + 182 * inner
            b = c[2] * (1 - inner) + 200 * inner
            row += bytes((int(max(0, min(255, r))), int(max(0, min(255, gch))),
                          int(max(0, min(255, b))), int(round(255 * cov))))
        rows.append(bytes(row))
    raw = b"".join(rows)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    # 8-bit RGBA (colour type 6), so the rounded corners stay transparent.
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)


if __name__ == "__main__":
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).with_name("cutefish-study.png")
    g = build()
    write_png(out, g)
    print("wrote", out)
