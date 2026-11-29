"""Rasterize a simple SVG logo (filled <path>s with fill-rule evenodd, group
translates; masks ignored) to a PNG with PIL, no SVG library needed. Handles
the path commands M L H V C S Q T A Z (absolute and relative).

    python3 tools/svg_raster.py in.svg out.png WIDTH [--black-to-white]

Used for the amiibo logo (assets/gfx/amiibo/amiibo_logo.svg ->
assets/gfx/amiibo/amiibo_logo.png): its black letters are drawn white, the
logo shows over a darkened screen.
"""
import math
import re
import sys
import xml.etree.ElementTree as ET

from PIL import Image, ImageChops, ImageDraw

SS = 4  # supersampling
NUM = re.compile(r"[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")
TOK = re.compile(r"[MmLlHhVvCcSsQqTtAaZz]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")


def arc_points(x1, y1, rx, ry, phi, fa, fs, x2, y2, n=16):
    if rx == 0 or ry == 0:
        return [(x2, y2)]
    rx, ry = abs(rx), abs(ry)
    c, s = math.cos(math.radians(phi)), math.sin(math.radians(phi))
    dx, dy = (x1 - x2) / 2, (y1 - y2) / 2
    xp, yp = c * dx + s * dy, -s * dx + c * dy
    lam = xp * xp / (rx * rx) + yp * yp / (ry * ry)
    if lam > 1:
        rx, ry = rx * math.sqrt(lam), ry * math.sqrt(lam)
    num = rx * rx * ry * ry - rx * rx * yp * yp - ry * ry * xp * xp
    den = rx * rx * yp * yp + ry * ry * xp * xp
    k = math.sqrt(max(0, num / den)) if den else 0
    if fa == fs:
        k = -k
    cxp, cyp = k * rx * yp / ry, -k * ry * xp / rx
    cx, cy = c * cxp - s * cyp + (x1 + x2) / 2, s * cxp + c * cyp + (y1 + y2) / 2

    def ang(ux, uy, vx, vy):
        a = math.atan2(ux * vy - uy * vx, ux * vx + uy * vy)
        return a

    t1 = ang(1, 0, (xp - cxp) / rx, (yp - cyp) / ry)
    dt = ang((xp - cxp) / rx, (yp - cyp) / ry, (-xp - cxp) / rx, (-yp - cyp) / ry)
    if not fs and dt > 0:
        dt -= 2 * math.pi
    elif fs and dt < 0:
        dt += 2 * math.pi
    pts = []
    for i in range(1, n + 1):
        t = t1 + dt * i / n
        pts.append((cx + rx * math.cos(t) * c - ry * math.sin(t) * s,
                    cy + rx * math.cos(t) * s + ry * math.sin(t) * c))
    return pts


def bez(p0, p1, p2, p3, n=12):
    return [tuple((1 - t) ** 3 * p0[i] + 3 * (1 - t) ** 2 * t * p1[i] + 3 * (1 - t) * t * t * p2[i] + t ** 3 * p3[i]
                  for i in range(2)) for t in (j / n for j in range(1, n + 1))]


def subpaths(d):
    toks = TOK.findall(d)
    i, cmd = 0, None
    x = y = sx = sy = 0.0
    last_c = None  # last cubic control point (for S)
    last_q = None
    cur, out = [], []

    def nums(k):
        nonlocal i
        v = [float(t) for t in toks[i:i + k]]
        i += k
        return v

    while i < len(toks):
        t = toks[i]
        if re.match(r"[A-Za-z]", t):
            cmd = t
            i += 1
            if cmd in "Zz":
                if cur:
                    out.append(cur)
                cur = []
                x, y = sx, sy
                last_c = last_q = None
                continue
        rel = cmd.islower()
        C = cmd.upper()
        ox, oy = (x, y) if rel else (0, 0)
        if C == "M":
            a, b = nums(2)
            if cur:
                out.append(cur)
            x, y = ox + a, oy + b
            sx, sy = x, y
            cur = [(x, y)]
            cmd = "l" if rel else "L"
            last_c = last_q = None
        elif C == "L":
            a, b = nums(2)
            x, y = ox + a, oy + b
            cur.append((x, y))
            last_c = last_q = None
        elif C == "H":
            (a,) = nums(1)
            x = (x if rel else 0) + a
            cur.append((x, y))
            last_c = last_q = None
        elif C == "V":
            (b,) = nums(1)
            y = (y if rel else 0) + b
            cur.append((x, y))
            last_c = last_q = None
        elif C == "C":
            a = nums(6)
            p1, p2, p3 = (ox + a[0], oy + a[1]), (ox + a[2], oy + a[3]), (ox + a[4], oy + a[5])
            cur += bez((x, y), p1, p2, p3)
            last_c, last_q = p2, None
            x, y = p3
        elif C == "S":
            a = nums(4)
            p1 = (2 * x - last_c[0], 2 * y - last_c[1]) if last_c else (x, y)
            p2, p3 = (ox + a[0], oy + a[1]), (ox + a[2], oy + a[3])
            cur += bez((x, y), p1, p2, p3)
            last_c, last_q = p2, None
            x, y = p3
        elif C == "Q":
            a = nums(4)
            q, p3 = (ox + a[0], oy + a[1]), (ox + a[2], oy + a[3])
            p1 = (x + 2 / 3 * (q[0] - x), y + 2 / 3 * (q[1] - y))
            p2 = (p3[0] + 2 / 3 * (q[0] - p3[0]), p3[1] + 2 / 3 * (q[1] - p3[1]))
            cur += bez((x, y), p1, p2, p3)
            last_q, last_c = q, None
            x, y = p3
        elif C == "T":
            a = nums(2)
            q = (2 * x - last_q[0], 2 * y - last_q[1]) if last_q else (x, y)
            p3 = (ox + a[0], oy + a[1])
            p1 = (x + 2 / 3 * (q[0] - x), y + 2 / 3 * (q[1] - y))
            p2 = (p3[0] + 2 / 3 * (q[0] - p3[0]), p3[1] + 2 / 3 * (q[1] - p3[1]))
            cur += bez((x, y), p1, p2, p3)
            last_q, last_c = q, None
            x, y = p3
        elif C == "A":
            a = nums(7)
            x2, y2 = ox + a[5], oy + a[6]
            cur += arc_points(x, y, a[0], a[1], a[2], int(a[3]), int(a[4]), x2, y2)
            x, y = x2, y2
            last_c = last_q = None
    if cur:
        out.append(cur)
    return out


def main(src, dst, width, black_to_white):
    root = ET.parse(src).getroot()
    vb = [float(v) for v in root.get("viewBox").split()]
    k = width / vb[2]
    W, H = int(round(vb[2] * k)), int(round(vb[3] * k))
    img = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    ns = "{http://www.w3.org/2000/svg}"

    def walk(el, tx, ty):
        tr = el.get("transform") or ""
        m = re.search(r"translate\(([^)]*)\)", tr)
        if m:
            v = [float(n) for n in NUM.findall(m.group(1))]
            tx, ty = tx + v[0], ty + (v[1] if len(v) > 1 else 0)
        if el.tag == ns + "path" and el.get("fill") not in (None, "none") and el.get("d"):
            col = el.get("fill").lstrip("#")
            if len(col) == 3:
                col = "".join(ch * 2 for ch in col)
            rgb = tuple(int(col[i:i + 2], 16) for i in (0, 2, 4))
            if black_to_white and rgb == (0, 0, 0):
                rgb = (255, 255, 255)
            mask = Image.new("L", img.size, 0)
            for sp in subpaths(el.get("d")):
                if len(sp) < 3:
                    continue
                one = Image.new("L", img.size, 0)
                ImageDraw.Draw(one).polygon([((px + tx - vb[0]) * k * SS, (py + ty - vb[1]) * k * SS) for px, py in sp], fill=255)
                mask = ImageChops.logical_xor(mask.convert("1"), one.convert("1")).convert("L")
            img.paste(Image.new("RGBA", img.size, rgb + (255,)), (0, 0), mask)
        for ch in el:
            if ch.tag in (ns + "defs", ns + "mask"):
                continue
            walk(ch, tx, ty)

    walk(root, 0, 0)
    img.resize((W, H), Image.LANCZOS).save(dst)
    print(dst, (W, H))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], int(sys.argv[3]), "--black-to-white" in sys.argv)
