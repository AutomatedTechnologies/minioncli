#!/usr/bin/env python3
"""MinionCLI app icon generator — pure stdlib, deterministic.

Derived from the Academy Minion/JavaDistro mark geometry and palette
(files/javadistro/logo/make-logo.py, Minion 2026-12-19: warm-charcoal
squircle, layered brass diamond, ink cut, paper core). Distinct from
JavaDistro's icon: the paper core is a terminal prompt chevron
(>_) in paper on the ink diamond, not a paper diamond — the CLI
reading of the same mark. No runtime/template art.
"""
import struct, sys, zlib
from pathlib import Path

CHARCOAL_TOP = (42, 38, 32)
CHARCOAL_BOT = (22, 21, 19)
EDGE = (53, 48, 42)
BRASS_HI = (222, 190, 128)
BRASS_LO = (168, 130, 66)
INK = (29, 23, 12)
PAPER = (243, 239, 230)

def lerp(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))

def render(size):
    # Render at 4x, box-downsample for antialiasing.
    ss = 4
    S = size * ss
    inset = S * 100 / 1024
    radius = S * 185 / 1024
    cx = cy = S / 2
    r_out = S * 252 / 1024
    r_ink = S * 158 / 1024
    # prompt chevron: two strokes forming > plus underscore bar
    chev_x0, chev_x1 = cx - S * 62 / 1024, cx + S * 8 / 1024
    chev_y0, chev_y1 = cy - S * 58 / 1024, cy + S * 58 / 1024
    stroke = S * 26 / 1024
    bar_x0, bar_x1 = cx + S * 34 / 1024, cx + S * 96 / 1024
    bar_y = cy + S * 58 / 1024
    px = []
    for y in range(S):
        row = []
        for x in range(S):
            # squircle body (rounded rect SDF)
            qx = abs(x - cx) - (cx - inset - radius)
            qy = abs(y - cy) - (cy - inset - radius)
            ax, ay = max(qx, 0), max(qy, 0)
            dist = (ax * ax + ay * ay) ** 0.5 + min(max(qx, qy), 0) - radius
            if dist > 0:
                row.append((0, 0, 0, 0)); continue
            col = lerp(CHARCOAL_TOP, CHARCOAL_BOT, y / max(1, S - 1))
            if dist > -S * 3 / 1024:
                col = EDGE
            d = abs(x - cx) + abs(y - cy)
            if d <= r_out:
                col = lerp(BRASS_HI, BRASS_LO, y / max(1, S - 1))
            if d <= r_ink:
                col = INK
                # chevron strokes: distance to the two segments
                def seg_dist(px_, py_, ax_, ay_, bx_, by_):
                    vx, vy = bx_ - ax_, by_ - ay_
                    t = max(0, min(1, ((px_ - ax_) * vx + (py_ - ay_) * vy) /
                                       (vx * vx + vy * vy)))
                    dx, dy = px_ - (ax_ + t * vx), py_ - (ay_ + t * vy)
                    return (dx * dx + dy * dy) ** 0.5
                if (seg_dist(x, y, chev_x0, chev_y0, chev_x1, cy) <= stroke / 2 or
                    seg_dist(x, y, chev_x1, cy, chev_x0, chev_y1) <= stroke / 2 or
                    (bar_x0 <= x <= bar_x1 and abs(y - bar_y) <= stroke / 2)):
                    col = PAPER
            row.append(col + (255,))
        px.append(row)
    out = []
    for y in range(size):
        row = []
        for x in range(size):
            acc = [0, 0, 0, 0]
            for dy in range(ss):
                for dx in range(ss):
                    p = px[y * ss + dy][x * ss + dx]
                    for i in range(4):
                        acc[i] += p[i]
            row.append(tuple(round(a / (ss * ss)) for a in acc))
        out.append(row)
    return out

def png_bytes(pixels):
    h = len(pixels); w = len(pixels[0])
    raw = b"".join(b"\x00" + b"".join(struct.pack("BBBB", *p) for p in row)
                   for row in pixels)
    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
            chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))

def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("MinionCLI.icns")
    sizes = [(b"icp4", 16), (b"ic11", 32), (b"icp5", 32), (b"ic12", 64),
             (b"ic07", 128), (b"ic13", 256), (b"ic08", 256),
             (b"ic14", 512), (b"ic09", 512), (b"ic10", 1024)]
    master = render(1024)
    def downsample(s):
        if s == 1024: return master
        f = 1024 // s
        out = []
        for y in range(s):
            row = []
            for x in range(s):
                acc = [0, 0, 0, 0]
                for dy in range(f):
                    for dx in range(f):
                        q = master[y * f + dy][x * f + dx]
                        for i in range(4): acc[i] += q[i]
                row.append(tuple(round(a / (f * f)) for a in acc))
            out.append(row)
        return out
    rendered = {}
    chunks = b""
    for ostype, s in sizes:
        if s not in rendered:
            rendered[s] = png_bytes(downsample(s))
        data = rendered[s]
        chunks += ostype + struct.pack(">I", len(data) + 8) + data
    out.write_bytes(b"icns" + struct.pack(">I", len(chunks) + 8) + chunks)
    print(f"icon {out} {out.stat().st_size} B, {len(sizes)} payloads")

if __name__ == "__main__":
    main()
