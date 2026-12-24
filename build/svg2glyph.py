"""Turns an SVG icon into the path text the mod draws (RenderCore::BuildGridGlyph).

    python build/svg2glyph.py icon.svg [more.svg ...]

The output uses only absolute M/L/Q/C/Z, in a 24-unit grid with y pointing up;
icons drawn on another grid (20 px ones) are scaled to it.
"""
import math
import re
import sys

ARGS = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "T": 2, "A": 7, "Z": 0}


def tokens(d):
    """Yields (command, arguments). Arc flags may be glued together ("0 013.4 5"), so they are read one digit at a time."""
    number = re.compile(r"[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")
    i, cmd = 0, None
    while True:
        while i < len(d) and d[i] in " ,\t\r\n":
            i += 1
        if i >= len(d):
            return
        if d[i].isalpha():
            cmd = d[i]
            i += 1
            if cmd in "zZ":
                yield cmd, []
                continue
        args = []
        for k in range(ARGS[cmd.upper()]):
            while d[i] in " ,\t\r\n":
                i += 1
            if cmd in "aA" and k in (3, 4):
                args.append(float(d[i]))
                i += 1
            else:
                m = number.match(d, i)
                args.append(float(m.group()))
                i = m.end()
        yield cmd, args
        cmd = {"M": "L", "m": "l"}.get(cmd, cmd)


def arc(x0, y0, rx, ry, rot, large, sweep, x, y):
    """An SVG arc as cubic curves (SVG 1.1 appendix F.6)."""
    if (x0, y0) == (x, y):
        return []
    if rx == 0 or ry == 0:
        return [(x0, y0, x, y, x, y)]
    phi = math.radians(rot)
    c, s = math.cos(phi), math.sin(phi)
    dx, dy = (x0 - x) / 2, (y0 - y) / 2
    xp, yp = c * dx + s * dy, -s * dx + c * dy
    rx, ry = abs(rx), abs(ry)
    grow = xp * xp / (rx * rx) + yp * yp / (ry * ry)
    if grow > 1:
        rx, ry = rx * math.sqrt(grow), ry * math.sqrt(grow)
    num = rx * rx * ry * ry - rx * rx * yp * yp - ry * ry * xp * xp
    k = math.sqrt(max(0.0, num / (rx * rx * yp * yp + ry * ry * xp * xp))) * (-1 if large == sweep else 1)
    cxp, cyp = k * rx * yp / ry, -k * ry * xp / rx
    cx, cy = c * cxp - s * cyp + (x0 + x) / 2, s * cxp + c * cyp + (y0 + y) / 2
    a0 = math.atan2((yp - cyp) / ry, (xp - cxp) / rx)
    a1 = math.atan2((-yp - cyp) / ry, (-xp - cxp) / rx)
    da = a1 - a0
    if sweep and da < 0:
        da += 2 * math.pi
    if not sweep and da > 0:
        da -= 2 * math.pi
    n = max(1, math.ceil(abs(da) / (math.pi / 2) - 1e-6))
    t = 4 / 3 * math.tan(da / n / 4)

    def at(ux, uy):
        return c * rx * ux - s * ry * uy + cx, s * rx * ux + c * ry * uy + cy

    out = []
    for i in range(n):
        a, b = a0 + da * i / n, a0 + da * (i + 1) / n
        p1 = at(math.cos(a) - t * math.sin(a), math.sin(a) + t * math.cos(a))
        p2 = at(math.cos(b) + t * math.sin(b), math.sin(b) - t * math.cos(b))
        out.append((*p1, *p2, *at(math.cos(b), math.sin(b))))
    return out


def convert(d, scale):
    out = []

    def emit(op, *pts):
        out.append(op + "".join(f" {round(v * scale * (1 if i % 2 == 0 else -1), 3) + 0:g}" for i, v in enumerate(pts)))

    x = y = sx = sy = 0.0
    ctrl, prev = None, ""
    for cmd, a in tokens(d):
        op = cmd.upper()
        if cmd.islower() and op != "Z":
            if op == "H":
                a = [a[0] + x]
            elif op == "V":
                a = [a[0] + y]
            elif op == "A":
                a = a[:5] + [a[5] + x, a[6] + y]
            else:
                a = [v + (x if i % 2 == 0 else y) for i, v in enumerate(a)]
        if op == "H":
            op, a = "L", [a[0], y]
        elif op == "V":
            op, a = "L", [x, a[0]]
        if op == "S":
            first = (2 * x - ctrl[0], 2 * y - ctrl[1]) if prev in "CS" and ctrl else (x, y)
            op, a = "C", [*first, *a]
            was = "S"
        elif op == "T":
            raise SystemExit("smooth quadratic curves (T) aren't needed by any icon so far")
        else:
            was = op
        if op == "Z":
            out.append("Z")
            x, y = sx, sy
        elif op == "A":
            for curve in arc(x, y, *a):
                emit("C", *curve)
            x, y = a[5], a[6]
        else:
            emit(op, *a)
            if op == "C":
                ctrl = (a[2], a[3])
            x, y = a[-2], a[-1]
            if op == "M":
                sx, sy = x, y
        prev = was
    return " ".join(out)


def glyph(path):
    text = open(path, encoding="utf-8").read()
    size = float(re.search(r'viewBox="0 0 ([\d.]+) ', text).group(1))
    return " ".join(convert(d, 24 / size) for d in re.findall(r'\sd="([^"]+)"', text))


if __name__ == "__main__":
    for name in sys.argv[1:]:
        print(f"{name}\n{glyph(name)}\n")
