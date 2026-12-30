"""Direction C, an engraving. White lines on night, as on an old bank note: there is no grey, only lines that
swell where the light falls and thin out where it does not. Each material has its own way of running."""
import numpy as np
from scipy import ndimage as nd
from shapely.geometry import Polygon, LineString, box
from shapely.ops import unary_union
from shapes import poly_path, path, rounded, FRETS
from look_a import Noise, inlay_shapes, MARKED, disc, smoothstep
from PIL import Image, ImageDraw

INK, NIGHT, ACCENT = "#dce8f6", "#080c17", "#4df0b4"
S, X0, X1, Y0, Y1 = 2, -262, 948, -222, 222
W, H = (X1 - X0) * S, (Y1 - Y0) * S
LAMP = np.array([470.0, -400.0, 300.0])


class Tone:
    """How bright the body is at a place, from its height and the lamp."""
    def __init__(self, poly, edge, rise, dome=0.0, bumps=None, soft=0.0):
        im = Image.new("L", (W, H)); d = ImageDraw.Draw(im)
        put = lambda r: [((x - X0) * S, (y - Y0) * S) for x, y in r.coords]
        for g in getattr(poly, "geoms", [poly]):
            d.polygon(put(g.exterior), fill=1)
            for r in g.interiors: d.polygon(put(r), fill=0)
        self.d = nd.distance_transform_edt(np.asarray(im)) / S
        yy, xx = np.mgrid[0:H, 0:W]; self.xx, self.yy = xx / S + X0, yy / S + Y0
        t = np.clip(self.d / edge, 0, 1)
        h = rise * (np.sqrt(1 - (1 - t) ** 2) if dome else t)
        if bumps is not None: h = h + bumps(self.d, self.xx, self.yy)
        if soft: h = nd.gaussian_filter(h, soft * S)
        gy, gx = np.gradient(h, 1 / S)
        n = np.stack([-gx, -gy, np.ones_like(h)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
        to = LAMP - np.stack([self.xx, self.yy, h], -1); far = np.linalg.norm(to, axis=-1); to /= far[..., None]
        self.v = np.clip((n * to).sum(-1), 0, 1) * (500 / far) ** 1.6
        self.v += 0.55 * np.clip(n @ np.array([0.52, 0.80, 0.30]) - 0.32, 0, 1)     # a faint light from below draws the far edge
        lane = 48 + (self.xx - 520) * 0.02
        self.v *= 1 - 0.42 * smoothstep(lane + 7, lane - 3, np.abs(self.yy)) * (self.xx > 0)      # quieter under the strings

    def __call__(self, x, y):
        return nd.map_coordinates(self.v, [(np.asarray(y) - Y0) * S, (np.asarray(x) - X0) * S], order=1, mode="nearest")


def swell(points, widths, least=0.16):
    """A line of changing width, as one filled shape for each stretch that is wide enough to print."""
    p, w = np.asarray(points, float), np.asarray(widths, float)
    d = np.gradient(p, axis=0); n = np.c_[-d[:, 1], d[:, 0]] / np.maximum(np.hypot(d[:, 0], d[:, 1]), 1e-6)[:, None]
    out, on = "", w > least
    i = 0
    while i < len(p):
        if not on[i]: i += 1; continue
        j = i
        while j + 1 < len(p) and on[j + 1]: j += 1
        if j - i >= 1:
            ww = w[i:j + 1].copy(); ww[0] *= 0.3; ww[-1] *= 0.3
            a, b = p[i:j + 1] + n[i:j + 1] * ww[:, None] / 2, p[i:j + 1] - n[i:j + 1] * ww[:, None] / 2
            out += "M" + "L".join(f"{x:.1f} {y:.1f}" for x, y in np.r_[a, b[::-1]]) + "Z"
        i = j + 1
    return out


def cut(line, poly):
    """The stretches of a line that lie inside."""
    got = LineString(line).intersection(poly)
    for g in getattr(got, "geoms", [got]):
        if g.geom_type == "LineString" and g.length > 1.5:
            yield g


def along(g, step=2.4):
    n = max(2, int(g.length / step) + 1)
    return np.array([g.interpolate(t).coords[0] for t in np.linspace(0, g.length, n)])


def hatch(poly, lines, gap, tone, gain=1.0, base=0.0, most=0.82, step=2.4):
    out = ""
    for l in lines:
        for g in cut(l, poly):
            p = along(g, step)
            t = np.clip(base + gain * tone(p[:, 0], p[:, 1]), 0, most)
            out += swell(p, gap * t)
    return out


def straight(poly, angle, gap):
    x0, y0, x1, y1 = poly.bounds; c = np.array([(x0 + x1) / 2, (y0 + y1) / 2]); r = np.hypot(x1 - x0, y1 - y0) / 2 + 5
    u = np.array([np.cos(angle), np.sin(angle)]); n = np.array([-u[1], u[0]])
    return [[c + n * k - u * r, c + n * k + u * r] for k in np.arange(-r, r, gap)]


def rings(poly, first, last, gap, join=2):
    out = []
    for d in np.arange(first, last, gap):
        q = poly.buffer(-d, join_style=join)
        for g in getattr(q, "geoms", [q]):
            if not g.is_empty:
                out += [np.array(r.coords) for r in [g.exterior, *g.interiors]]
    return out


ink = lambda d, extra="": f'<path d="{d}" fill="{INK}" {extra}/>' if d else ""
void = lambda p: f'<path d="{poly_path(p)}" fill="{NIGHT}" fill-rule="evenodd"/>'
draw_line = lambda d, w, c=INK, extra="": f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linejoin="round" {extra}/>'


def outline(poly, w=1.1):
    return void(poly) + draw_line(poly_path(poly), w)


# ------------------------------------------------------------------ the bodies

def stone(poly, solid=True):
    """Matte black: cut facets round the edge, and almost nothing on the flat."""
    tone = Tone(poly, 15, 15, bumps=lambda d, x, y: np.clip(d - 15, 0, 34) * 0.20)
    out = outline(poly, 1.3)
    rim = poly.difference(poly.buffer(-15, join_style=2))
    flat = poly.buffer(-15, join_style=2)
    out += ink(hatch(rim, rings(poly, 1.6, 15, 1.9), 1.9, lambda x, y: tone(x, y) ** 1.6, 1.15, -0.02))
    out += draw_line(poly_path(flat), 0.7)
    if not flat.is_empty:
        out += ink(hatch(flat.buffer(-1.5), straight(flat, -0.62, 3.4), 3.4, lambda x, y: np.clip(tone(x, y), 0, 1.2) ** 1.7, 0.60, -0.045))
    return out


def timber(poly, gap=3.0):
    """Raw wood: the lines are the grain. They rise in one flame and break at the sawn end."""
    noise = Noise(8)
    warp = nd.gaussian_filter(noise((H, W), 380, 200, 2), 30 * S / 2)
    tone = Tone(poly, 14, 13, dome=1, bumps=lambda d, x, y: 3.2 * noise(d.shape, 110, 80, 2))
    grain = noise((H, W), 70, 4, 3)
    at = lambda a, x, y: nd.map_coordinates(a, [(y - Y0) * S, (x - X0) * S], order=1, mode="nearest")
    x0, y0, x1, y1 = poly.bounds
    lines = []
    for y in np.arange(y0 - 60, y1 + 60, gap):
        x = np.arange(x0 - 2, x1 + 2, 3.0); yy = y + 46 * at(warp, x, np.full_like(x, y))
        # one tall flame in the grain, off the middle, where the saw met the heart of the tree
        yy = yy - 30 * np.exp(-((x - 770) / 92) ** 2) * np.exp(-((y - 60) / 95) ** 2)
        lines.append(np.c_[x, yy])
    def shade(x, y):
        return np.clip(tone(x, y) * (0.60 + 0.62 * at(grain, x, y)), 0.03, 1)
    out = outline(poly, 1.6) + ink(hatch(poly.buffer(-1), lines, gap, shade, 0.98, 0.0))
    for y, l in ((-150, 60), (150, 120), (84, 70), (24, 40)) if x1 > 700 else ():      # cracks from the sawn end
        r = np.random.default_rng(int(y) + 200); x = np.arange(890, 890 - l, -7.0)
        for g in cut(np.c_[x, y + np.cumsum(r.normal(0, 1.0, len(x)))], poly):
            p = along(g, 4); p = p if p[0, 0] > p[-1, 0] else p[::-1]
            out += f'<path d="{swell(p, np.linspace(4.2, 0.4, len(p)))}" fill="{NIGHT}"/>'
    return out


def snow(poly, gap=4.0):
    """Frost: contour lines, as wind draws them in a drift, and hoar grains along the upper edge."""
    tone = Tone(poly, 62, 46, dome=1, soft=3)
    out = outline(poly, 1.2)
    out += ink(hatch(poly, rings(poly, 2.4, 190, gap, 1), gap, lambda x, y: tone(x, y) ** 0.8, 0.86, 0.02, 0.86))
    r = np.random.default_rng(3); specks = ""
    ring = poly.exterior
    for _ in range(int(ring.length * 1.6)):
        q = ring.interpolate(r.uniform(0, ring.length)); a, l = r.uniform(0, 2 * np.pi), r.gamma(1.3, 2.2)
        x, y = q.x + l * np.cos(a), q.y + l * np.sin(a); s = r.uniform(0.35, 1.1)
        specks += f"M{x - s:.1f} {y:.1f}L{x:.1f} {y - s:.1f}L{x + s:.1f} {y:.1f}L{x:.1f} {y + s:.1f}Z"
    return out + ink(specks)


def iron(poly, gap=2.4, scars=70, seed=6, gain=0.72):
    """Metal: level lines from the brush, broken by scars that show the night."""
    noise, r = Noise(seed), np.random.default_rng(seed)
    tone = Tone(poly, 5, 5); spots = noise((H, W), 90, 60, 4, 0.6)
    at = lambda x, y: nd.map_coordinates(spots, [(y - Y0) * S, (x - X0) * S], order=1, mode="nearest")
    x0, y0, x1, y1 = poly.bounds
    lines = [np.c_[np.arange(x0, x1 + 3, 3.0), np.full(len(np.arange(x0, x1 + 3, 3.0)), y)] for y in np.arange(y0 + 1, y1, gap)]
    out = outline(poly, 1.3) + ink(hatch(poly.buffer(-1), lines, gap, lambda x, y: np.clip(tone(x, y) * (1.05 - 1.25 * np.clip(at(x, y) + 0.12, 0, 0.75)), 0, 1), gain))
    dark, light = "", ""
    cuts = [((r.uniform(x0, x1), r.uniform(y0, y1)), r.normal(0.6, 0.35), r.gamma(1.6, 15), 1.9) for _ in range(scars)]
    if scars > 60: cuts += [((722 + 11 * i, 66 + 3 * i), 1.02 + 0.03 * i, 78 - 6 * i, 4.6) for i in range(4)]     # four deep ones, side by side
    for (x, y), a, l, w in cuts:
        for g in cut([(x, y), (x + l * np.cos(a), y + l * np.sin(a))], poly.buffer(-2)):
            p = along(g, 4); ww = np.sin(np.linspace(0.25, np.pi - 0.1, len(p)))
            dark += swell(p, w * ww)
            if w > 3: light += swell(p + [-1.9, 0.6], 1.0 * ww)
    out += f'<path d="{dark}" fill="{NIGHT}"/>' + ink(light)
    return out + draw_line(poly_path(poly.buffer(-4.4, join_style=2)), 0.7)


def hull(poly, planks):
    """Dark wood in planks. The lines follow each plank to the stern."""
    tone = Tone(poly, 12, 11, dome=1, bumps=lambda d, x, y: 2.4 * (planks(x, y) % 1.0))
    noise = Noise(11); grain = noise((H, W), 80, 6, 3)
    at = lambda x, y: nd.map_coordinates(grain, [(y - Y0) * S, (x - X0) * S], order=1, mode="nearest")
    return outline(poly, 1.4), tone, at


def panel_of(inst):
    panel = Polygon(inst.panel); out = void(panel) + draw_line(poly_path(panel), 1.2)
    traces, pads = "", ""
    for i in range(12):
        y = -134 + 5.2 * i; x = 628 + 8 * (i % 3); s = 1 if i % 2 else -1
        pts = [(x, y), (x + 34 + 7 * i, y), (x + 39 + 7 * i, y + 5 * s), (x + 92 + 6 * i, y + 5 * s), (x + 97 + 6 * i, y), (866, y)]
        for g in cut(pts, panel.buffer(-4)):
            traces += path(np.array(g.coords), False)
            for q in (g.coords[0], g.coords[-1]): pads += poly_path(disc(*q, 1.8, 14))
    out += draw_line(traces, 0.75) + ink(pads)
    for b in (box(690, -110, 726, -92), box(752, -114, 776, -90), box(808, -120, 832, -94), box(646, -120, 662, -98)):
        out += void(b.buffer(1.5)) + outline(b, 0.9)
        legs = "".join(f"M{x:.1f} {y0:.1f}v{h}" for x in np.arange(b.bounds[0] + 2, b.bounds[2] - 1, 3.4) for y0, h in ((b.bounds[1], -3), (b.bounds[3], 3)))
        out += draw_line(legs, 0.9)
        out += draw_line("".join(path(np.array(g.coords), False) for l in straight(b, -0.7, 2.6) for g in cut(l, b.buffer(-1.5))), 0.45)
    return out


def bolt(x, y, r, a=0.6):
    c, s = np.cos(a) * r * 0.62, np.sin(a) * r * 0.62
    return outline(disc(x, y, r), 0.9) + draw_line(f"M{x - c:.1f} {y - s:.1f}L{x + c:.1f} {y + s:.1f}", 1.0)


def draw(inst, moving=None, backdrop=True):
    moving = moving or {}
    k, body, head, b = inst.key, inst.body_poly(), Polygon(inst.head), inst.scale
    if k == "industrial":
        head = head.difference(Polygon(rounded([(-60, -9, 2), (-122, -9, 2), (-128, -3, 2), (-128, 3, 2), (-122, 9, 2), (-60, 9, 2)])))
    out = ""
    for a in inst.tuners:       # keys
        (x0, y0), (x1, y1) = a.post, a.peg; w = 6 if inst.strings == 9 else 9
        out += outline(box(x1 - 1.5, min(y0, y1), x1 + 1.5, max(y0, y1)), 0.7) + outline(box(x1 - w, y1 - 4.6, x1 + w, y1 + 4.6).buffer(1, join_style=1), 0.9)
        out += draw_line("".join(f"M{x:.1f} {y1 - 4.4:.1f}v8.8" for x in np.arange(x1 + w * 0.1, x1 + w, 1.9)), 0.55)
    if k == "rhythm": out += stone(head) + stone(body)
    elif k == "heavy": out += timber(head, 2.6) + timber(body)
    elif k == "clean": out += snow(head, 3.6) + snow(body)
    elif k == "industrial":
        out += iron(head, seed=4, scars=24) + iron(body) + panel_of(inst)
        for x, y in ((612, -128), (846, -146), (578, 152), (846, 150), (450, 92), (556, 128), (874, -40), (874, 80), (668, 130)): out += bolt(x, y, 4.2, x)
    elif k == "finger":
        half = lambda x: 134 * np.sqrt(np.clip(1 - np.clip((x - 660) / 272, 0, 1) ** 2.3, 0.0004, 1)) + 4
        planks = lambda x, y: (y - 3) / half(x) * 4.5 + 9.5
        base, tone, at = hull(body, planks); out += timber(head, 2.4) + base
        x = np.arange(380, 931, 3.0)
        for i in range(-6, 60):
            v = -1.02 + (i + 0.5) * 2.04 / 54
            local = 3 + v * half(x); f = planks(700.0, 3 + v * half(700.0)) % 1.0
            gap = 2.04 / 54 * half(x)
            for g in cut(np.c_[x, local], body.buffer(-1)):
                p = along(g); w = np.interp(p[:, 0], x, gap)
                out += ink(swell(p, w * np.clip(tone(p[:, 0], p[:, 1]) * (0.70 + 0.55 * at(p[:, 0], p[:, 1])) * (0.45 + 0.75 * f), 0, 0.84)))
        for i in range(10):
            v = -1 + i * 2 / 9
            for g in cut(np.c_[x, 3 + v * half(x)], body.buffer(-1)): out += draw_line(path(along(g, 4), False), 2.1, NIGHT) + draw_line(path(along(g, 4) + [0, 1.0], False), 0.7)
    else:
        out += stone(head) + stone(body) + iron(Polygon(inst.plate), 2.2, 26, 5, 0.85)
        for x, y in ((784, -118), (866, -78), (866, 82), (802, 118), (752, 118), (738, -40)): out += bolt(x, y, 5, x)
    # the board stays dark, so that the strings and the lit places read
    board = Polygon(inst.neck())
    out += outline(board, 1.1)
    for n in range(1, FRETS + 1):
        x, hw = inst.fret(n), inst.half(inst.fret(n))
        out += draw_line(f"M{x:.2f} {-hw:.2f}V{hw:.2f}", 1.1, "#a9bad2") + draw_line(f"M{x + 1.6:.2f} {-hw:.2f}V{hw:.2f}", 0.35)
    for n in MARKED:
        for s in inlay_shapes(inst, n):
            out += draw_line(poly_path(s), 0.6) + draw_line("".join(path(np.array(g.coords), False) for l in straight(s, 0.0, 1.5) for g in cut(l, s)), 0.6)
    out += f'<path d="{poly_path(box(-5, -inst.half(0), 0, inst.half(0)))}" fill="{INK}"/>'
    for u in inst.pickups:
        hw = inst.half(u.x) + (1 if u.kind == "slim" else 5)
        shell = box(u.x - u.width / 2, -hw, u.x + u.width / 2, hw).buffer(1.5)
        out += void(shell.buffer(2.2)) + outline(shell, 1.2) + ink(hatch(shell.buffer(-1.5), straight(shell, np.pi / 2, 2.6), 2.6, lambda x, y: 0.05 + 0.16 * smoothstep(hw, -hw, y)))
        if u.kind == "bar":
            for d in (-u.width * 0.22, u.width * 0.22): out += f'<path d="{poly_path(box(u.x + d - 1.6, -hw + 7, u.x + d + 1.6, hw - 7))}" fill="{INK}"/>'
        else:
            for s in range(inst.strings):
                y = inst.string_y(s, u.x)
                for dx, dy in ([(0, 0)] if u.kind == "slim" else [(-u.width * 0.23, 0), (u.width * 0.23, 0)] if u.kind == "pole" else [(0, -4.2), (0, 4.2)]):
                    out += outline(disc(u.x + dx, y + dy, 2.7), 0.8) + ink(poly_path(disc(u.x + dx, y + dy, 1.1)))
    hw = inst.half(b); base = box(b - 9, -hw - 4, b + 33, hw + 4)
    out += void(base.buffer(2)) + outline(base, 1.2)
    w = inst.spacing(b) * 0.42
    for s in range(inst.strings):
        y = inst.string_y(s, b); sad = box(b - 5, y - w, b + 25 - 4 * s / inst.strings, y + w)
        out += outline(sad, 0.9) + ink(hatch(sad.buffer(-0.6), [[(b - 5, yy), (b + 30, yy)] for yy in np.arange(y - w + 1, y + w, 1.5)], 1.5, lambda px, py: 0.10 + 0.62 * smoothstep(b + 26, b - 4, px) * smoothstep(y + w, y - w, py)))
        out += bolt(b + 17 - 4 * s / inst.strings, y, 2.3, s)
    for x, y, r in inst.knobs:
        out += void(disc(x, y, r + 1.8)) + outline(disc(x, y, r), 1.0)
        out += draw_line("".join(f"M{x + r * 0.74 * np.cos(t):.1f} {y + r * 0.74 * np.sin(t):.1f}L{x + r * np.cos(t):.1f} {y + r * np.sin(t):.1f}" for t in np.linspace(0, 2 * np.pi, 40, endpoint=False)), 0.6)
        out += outline(disc(x, y, r * 0.70), 0.7) + draw_line(f"M{x} {y}L{x - r * 0.3:.1f} {y - r * 0.6:.1f}", 1.4)
    for a in inst.tuners:
        r = 4 if inst.strings == 9 else 6.3
        out += void(disc(*a.post, r + 1.4)) + outline(disc(*a.post, r), 1.0) + draw_line(poly_path(disc(*a.post, r * 0.5)), 0.7)
    return out + strings(inst, moving)


def strings(inst, moving, colour=INK, halo=True):
    b, out = inst.scale, ""
    one = lambda x0, y0, x1, y1, c, w: f'<line x1="{x0:.1f}" y1="{y0:.1f}" x2="{x1:.1f}" y2="{y1:.1f}" stroke="{c}" stroke-width="{w:.2f}"/>'
    for a in inst.tuners:
        s, g, end = a.string, inst.gauge(a.string) * 0.88, b + 10
        parts = [(*a.post, 0, inst.string_y(s, 0)), (0, inst.string_y(s, 0), end, inst.string_y(s, end))]
        if halo: out += "".join(one(*p, NIGHT, g + 2.2) for p in parts)     # a thin night line keeps it off the hatching
        out += one(*parts[0], colour, g)
        if s not in moving:
            out += one(*parts[1], colour, g); continue
        f, swing = moving[s]; x0 = inst.fret(f); y0, y1 = inst.string_y(s, x0), inst.string_y(s, b)
        if f: out += one(0, inst.string_y(s, 0), x0, y0, colour, g)
        x = np.linspace(0, 1, 70); lens = ""
        for c in np.linspace(-1, 1, 7):     # a moving string is a bundle of fine lines
            y = y0 + x * (y1 - y0) + c * swing * np.sin(np.pi * x) + (1 - abs(c)) * 0.35 * swing * np.sin(2 * np.pi * x)
            lens += path(np.c_[x0 + x * (b - x0), y], False)
        out += f'<path d="{path(np.r_[np.c_[x0 + x * (b - x0), y0 + x * (y1 - y0) - swing * np.sin(np.pi * x)], np.c_[x0 + x * (b - x0), y0 + x * (y1 - y0) + swing * np.sin(np.pi * x)][::-1]])}" fill="{NIGHT}" fill-opacity="0.75"/>'
        out += draw_line(lens, 0.62, ACCENT) + one(b, y1, end, inst.string_y(s, end), ACCENT, g)
        if f:
            xm = (inst.fret(f - 1) + x0) / 2; ym = inst.string_y(s, xm); r = min(inst.spacing(xm) * 0.46, (x0 - inst.fret(f - 1)) * 0.42)
            out += f'<circle cx="{xm:.1f}" cy="{ym:.1f}" r="{r + 1.5:.1f}" fill="{NIGHT}"/><circle cx="{xm:.1f}" cy="{ym:.1f}" r="{r:.1f}" fill="{ACCENT}"/>'
    return out
