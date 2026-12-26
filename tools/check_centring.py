#!/usr/bin/env python3
"""Checks that the power-off screen's three buttons stand dead centre, on a
screenshot of it (960 x 544, PNG), measured by what the Vita draws.

  * Three buttons, each centred across the screen, all the same width.
  * The same gap above and below the middle one, and the column centred from
    top to bottom.
  * Restart's word centred on its button.
PlayStation TV's screen: Standby and Power Off side by side, 40 apart and
centred together, Restart centred 24 under them, with its word centred.
Anything more than 0.75 px off fails.

  check_centring.py PICTURE...   pictures of anything else are skipped.
                                 Exit 1 if a button is off.
  check_centring.py --battery    the pictures in tests/centring, each a miss
                                 the check must still catch. Runs on every make.

No Pillow needed: PNGs are read here (8-bit, any colour type, not interlaced).
"""
import glob, os, struct, sys, zlib

TOLERANCE = 0.75
FIELD = 56       # the screen's own dark blue, by its brightest channel
INK = 8          # more than this many levels brighter than it is a button
TOP = 32         # below the status bar
HIGH = 92        # a button, as in Sony's file
LEFT = 60        # PlayStation TV's X, in the top left corner, ends before this
WHITE = 150      # every channel above this: the letters, on any button's colour
HERE = os.path.dirname(os.path.abspath(__file__))


def read_png(path):
    """Rows of each pixel's brightest channel, and of its darkest (0..255)."""
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos, idat, palette = 8, [], None
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = [body[i:i + 3] for i in range(0, len(body), 3)]
        elif kind == b"IDAT":
            idat.append(body)
        pos += 12 + n
    if depth != 8 or interlace:
        raise ValueError("only 8-bit, not interlaced PNGs")
    bpp = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(b"".join(idat))
    stride = w * bpp
    rows, low, prev = [], [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = line
        if ctype == 3: px = [palette[v] for v in line]
        elif ctype in (0, 4): px = [(v,) for v in line[::bpp]]
        else: px = [line[i:i + 3] for i in range(0, stride, bpp)]
        rows.append([max(p) for p in px])
        low.append([min(p) for p in px])
    return rows, low


def word_off(low, top, span):
    """How far a button's word is from its middle (None without a word)."""
    xs = [x for y in range(top + 24, top + 78) for x in range(span[0] + 20, span[1] - 20) if low[y][x] > WHITE]
    return (min(xs) + max(xs) + 1) / 2 - sum(span) / 2 if xs else None


def measure_tv(low, w, tops, pair, spans):
    """The highlighted button has a glow round it, up to 3 px and the same all
    round: so each button is measured by its middle, and the space between the
    rows is exact only when nothing is highlighted."""
    if len(tops) < 2:
        return ["Restart isn't under Standby and Power Off"], ""
    bad = []
    left, right, own = [sum(s) / 2 for s in (*pair, spans[1])]
    wide = [b - a for a, b in (*pair, spans[1])]
    lit = max(wide) - min(wide) > 1
    if abs((left + right) / 2 - w / 2) > TOLERANCE:
        bad.append("Standby and Power Off are %g px off the middle" % ((left + right) / 2 - w / 2))
    if abs(right - left - 380) > 2 * TOLERANCE:
        bad.append("Standby and Power Off are %g px apart, middle to middle, not 380" % (right - left))
    if abs(tops[1] - tops[0] - HIGH - 24) > (3 if lit else 0):
        bad.append("Restart is %d px under them, not 24" % (tops[1] - tops[0] - HIGH))
    if abs(own - w / 2) > TOLERANCE:
        bad.append("Restart is %g px off the middle" % (own - w / 2))
    if max(wide) - min(wide) > 6:
        bad.append("the buttons aren't the same width")
    off = word_off(low, tops[1], spans[1])
    if off is None or abs(off) > TOLERANCE:
        bad.append("Restart has no word" if off is None else "Restart's word is %g px off its middle" % off)
    return bad, "PlayStation TV: middles at x %g, %g, Restart %g, tops at y %d, %d%s" % (
        left, right, own, *tops[:2], ", one highlighted" if lit else "")


def measure(path):
    """(what's wrong, the sizes), or None when it isn't a picture of the screen"""
    rows, low = read_png(path)
    w, h = len(rows[0]), len(rows)
    flat = sum(v == FIELD for r in rows[TOP:] for v in r)
    if (w, h) != (960, 544) or flat < 0.6 * w * (h - TOP):
        return None
    # A button starts at a row with a long run of ink, and is 92 px high (the
    # grey one shows only at its glossy top and its bottom edge).
    wide = [y for y in range(TOP, h) if sum(v > FIELD + INK for v in rows[y][LEFT:]) > 250]
    tops = []
    for y in wide:
        if y - 1 not in wide and (not tops or y >= tops[-1] + HIGH):
            tops.append(y)
    spans = []
    for y in tops:
        ink = [x for r in rows[y + 1:y + 12] for x, v in enumerate(r) if x >= LEFT and v > FIELD + INK]
        spans.append((min(ink), max(ink) + 1))
    bad = []
    # Side by side in the top row, with the screen's own blue between: PlayStation TV's.
    if tops and spans[0][1] - spans[0][0] > 600:
        cols = [x for x in range(*spans[0]) if any(r[x] > FIELD + INK for r in rows[tops[0] + 1:tops[0] + 12])]
        gap = max(range(1, len(cols)), key=lambda i: cols[i] - cols[i - 1])
        return measure_tv(low, w, tops, ((cols[0], cols[gap - 1] + 1), (cols[gap], cols[-1] + 1)), spans)
    if len(tops) != 3:
        return ["%d buttons found, not 3" % len(tops)], ""
    for name, (a, b) in zip(("top", "middle", "bottom"), spans):
        off = (a + b) / 2 - w / 2
        if abs(off) > TOLERANCE:
            bad.append("the %s button is %g px %s of the middle" % (name, abs(off), "right" if off > 0 else "left"))
    if max(b - a for a, b in spans) - min(b - a for a, b in spans) > 6:  # the grey one's sides fade out
        bad.append("the buttons aren't the same width")
    if tops[1] - tops[0] != tops[2] - tops[1]:
        bad.append("they are %d and %d px apart" % (tops[1] - tops[0], tops[2] - tops[1]))
    middle = tops[1] + HIGH / 2
    if abs(middle - h / 2) > TOLERANCE:
        bad.append("the column is %g px off the middle, top to bottom" % (middle - h / 2))
    off = word_off(low, tops[0], spans[0])
    if off is not None and abs(off) > TOLERANCE:
        bad.append("the top button's word is %g px off its middle" % off)
    return bad, "buttons at x %s, tops at y %s" % (", ".join("%d-%d" % s for s in spans), ", ".join(map(str, tops)))


def main(args):
    failed = 0
    if args == ["--battery"]:
        kept = sorted(glob.glob(os.path.join(HERE, "..", "tests", "centring", "*.png")))
        for p in kept:
            r = measure(p)
            caught = bool(r and r[0])
            print("%s %s: %s" % ("ok  " if caught else "MISS", os.path.basename(p), "; ".join(r[0]) if caught else "no longer caught"))
            failed += not caught
        print("check_centring: %s" % ("FAILED" if failed or not kept else "every kept miss is still caught"))
        return 1 if failed or not kept else 0
    for p in args:
        r = measure(p)
        if r is None:
            continue
        failed += bool(r[0])
        print("%s: %s (%s)" % (os.path.basename(p), "OFF CENTRE: " + "; ".join(r[0]) if r[0] else "centred", r[1]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
