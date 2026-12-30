"""Direction B, a poster. Flat planes with hard edges: one tone for the light side, one for the dark side,
no gradients and no texture. Everything is a filled shape."""
import numpy as np
from shapely import affinity
from shapely.geometry import Polygon, LineString, box
from shapely.ops import unary_union
from shapes import poly_path, rounded, FRETS
from look_a import inlay_shapes, MARKED, disc

FROST, NIGHT, ACCENT = "#e8f0fa", "#080c17", "#4df0b4"

TONES = {   # body, lit edge, shaded edge, detail, fretboard, fret, inlay, hardware, hardware dark, disc behind
    "rhythm":     ("#1b2234", "#4a5877", "#0d1220", "#2a344d", "#111726", "#7f8fae", "#dfe9f7", "#a9b8d1", "#34405b", "#31486f"),
    "heavy":      ("#4b3226", "#7d5640", "#2a1b16", "#5f412f", "#1e1514", "#b39a86", "#c79f78", "#8d8074", "#171214", "#26395a"),
    "clean":      ("#cfdcea", "#f5f9ff", "#93a9c4", "#e2ebf6", "#4b5874", "#c4d2e4", "#f5f9ff", "#7288a8", "#3a4966", "#24375a"),
    "industrial": ("#66758d", "#a3b2c8", "#3a465b", "#8291a8", "#161c2a", "#93a3bb", "#cbd7e6", "#cbd7e6", "#20283a", "#263a5c"),
    "finger":     ("#6e3a22", "#a4613a", "#3d1f16", "#874a2c", "#25140f", "#bd9478", "#e0ae7e", "#c9b79f", "#1c1211", "#263a5c"),
    "drive":      ("#161c2b", "#42506d", "#0b0f1a", "#232c41", "#0e1320", "#8796b1", "#b9c7dc", "#c3d0e2", "#2a3449", "#38507a"),
}
SLANT = 0.42


def fill(p, colour, extra=""):
    return f'<path d="{poly_path(p)}" fill="{colour}" fill-rule="evenodd" {extra}/>' if not p.is_empty else ""


def edges(p, t):
    """The body with a lit and a shaded plane along its edge, cut hard."""
    lit = p.difference(affinity.translate(p, 7, 10))
    dark = p.difference(affinity.translate(p, -6, -10))
    return fill(p, t[0]) + fill(dark, t[2]) + fill(lit, t[1])


def ribbon(points, widths):
    p, w = np.array(points, float), np.array(widths, float)[:, None] / 2
    d = np.gradient(p, axis=0); n = np.c_[-d[:, 1], d[:, 0]] / np.maximum(np.hypot(d[:, 0], d[:, 1]), 1e-6)[:, None]
    return Polygon(np.r_[p + n * w, (p - n * w)[::-1]]).buffer(0)


def body_detail(inst, body, t):
    r, k, out = np.random.default_rng(4), inst.key, ""
    inner = body.buffer(-9, join_style=2)
    if k == "rhythm":       # one broad cut through the black, like a split stone
        blade = Polygon([(508, 200), (960, -120), (960, -20), (640, 200)])
        out += fill(inner.buffer(-9, join_style=2).intersection(blade), t[3])
        out += fill(inner.buffer(-9, join_style=2).intersection(Polygon([(528, -200), (720, -200), (600, -110), (520, -90)])), t[3])
    if k == "heavy":        # growth rings as cut paper
        x = np.linspace(430, 900, 90)
        for i, y in enumerate(range(-186, 200, 21)):
            bump = 34 * np.exp(-((x - 745) / 62) ** 2) * np.exp(-((y - 112) / 60) ** 2) * (1 if y > 112 else -1)
            wave = 6 * np.sin(x / 74 + i * 0.5) + 3 * np.sin(x / 33 + i * 1.7)
            w = 2.0 + 4.5 * np.clip(np.sin(x / 95 + i * 1.3) * 0.5 + 0.5, 0, 1)
            out += fill(ribbon(np.c_[x, y + bump + wave], w).intersection(inner), t[3] if i % 3 else t[2])
    if k == "clean":        # snow lies on the upper side and has slid at one place
        x = np.linspace(440, 910, 60)
        drift = Polygon(np.r_[np.c_[x, -62 + 26 * np.sin(x / 63) - 0.10 * (x - 560)], [(910, -260), (440, -260)]])
        out += fill(body.intersection(drift), t[1])
    if k == "industrial":
        out += fill(unary_union([box(430, y, 900, y + 2.2) for y in range(-150, 170, 11)]).intersection(inner), "#5c6a81")
        for i in range(5):
            out += fill(Polygon([(742 + 13 * i, 70), (746 + 13 * i, 70), (790 + 13 * i, 158), (787 + 13 * i, 158)]).intersection(inner), t[1])
        panel = Polygon(inst.panel)
        out += fill(panel, t[2]) + fill(panel.buffer(-4, join_style=2), "#10202c")
        traces = []
        for i in range(8):
            y = -133 + 8 * i; x = 628 + 9 * (i % 3)
            pts = [(x, y), (x + 40 + 11 * i, y), (x + 48 + 11 * i, y + 8), (x + 96 + 9 * i, y + 8), (x + 104 + 9 * i, y), (870, y)]
            traces.append(LineString(pts).buffer(0.9)); traces.append(disc(x, y, 2.4))
        out += fill(unary_union(traces).intersection(panel.buffer(-7)), "#c08a5c")
        for b in (box(690, -108, 724, -92), box(752, -112, 776, -90), box(808, -118, 830, -94), box(644, -120, 660, -98)):
            out += fill(b, "#0a1018") + fill(box(b.bounds[0], b.bounds[1], b.bounds[2], b.bounds[1] + 3), "#2d3b52")
        for x, y in ((612, -126), (846, -126), (578, 152), (846, 150), (450, 92), (556, 128), (870, -40), (870, 80)):
            out += fill(disc(x, y, 4.6), t[8]) + fill(box(x - 2.8, y - 0.8, x + 2.8, y + 0.8), t[7])
    if k == "finger":       # planks, as in a rowing boat
        x = np.linspace(380, 929, 120)
        half = 134 * np.sqrt(np.clip(1 - np.clip((x - 660) / 272, 0, 1) ** 2.3, 0.0004, 1)) + 4
        cut = [3 + v * half for v in np.linspace(-1, 1, 10)]
        for i in range(9):
            plank = Polygon(np.r_[np.c_[x, cut[i]], np.c_[x, cut[i + 1]][::-1]]).buffer(0)
            out += fill(plank.intersection(body), (t[0], t[3], t[0], "#7a4228", t[3], t[0], "#7a4228", t[0], "#643420")[i])
            out += fill(ribbon(np.c_[x, cut[i]], np.full(120, 2.6)).intersection(body), t[2])
        out += fill(body.difference(affinity.translate(body, 6, 9)), t[1]) + fill(body.difference(affinity.translate(body, -5, -9)), t[2])
    if k == "drive":
        plate = Polygon(inst.plate)
        out += fill(affinity.translate(plate, 4, 7).intersection(body), t[2]) + fill(plate, "#8fa0ba")
        for a, w in ((716, 34), (772, 12), (800, 50)):
            band = Polygon([(a, 150), (a + w, 150), (a + w + 140, -150), (a + 140, -150)])
            out += fill(band.intersection(plate), "#b7c5da")
        out += fill(plate.difference(affinity.translate(plate, 4, 5)), "#e3ecf8")
        for x, y in ((784, -118), (866, -78), (866, 82), (802, 118), (752, 118), (736, -40)):
            out += fill(disc(x, y, 5.4), "#2a3449") + fill(box(x - 3.2, y - 0.9, x + 3.2, y + 0.9), "#b7c5da")
    return out


def draw(inst, moving=None, backdrop=True):
    """moving: {string: (fret, swing in mm)}"""
    moving = moving or {}
    t, body, head, e = TONES[inst.key], inst.body_poly(), Polygon(inst.head), inst.board_end
    out = ""
    if backdrop:
        cx = 700
        out += f'<circle cx="{cx}" cy="0" r="206" fill="{t[9][:7]}"/>'
    if inst.key == "industrial":
        head = head.difference(Polygon(rounded([(-60, -9, 2), (-122, -9, 2), (-128, -3, 2), (-128, 3, 2), (-122, 9, 2), (-60, 9, 2)])))
    for a in inst.tuners:
        (x0, y0), (x1, y1) = a.post, a.peg
        w = 6 if inst.strings == 9 else 9
        out += fill(box(x1 - 1.6, min(y0, y1), x1 + 1.6, max(y0, y1)), t[8]) + fill(box(x1 - w, y1 - 4.5, x1 + w, y1 + 4.5), t[7])
    out += edges(head, t) + (edges(body, t) if inst.key != "finger" else fill(body, t[0])) + body_detail(inst, body, t)
    board = Polygon(inst.neck())
    out += fill(affinity.translate(board, 0, 6).intersection(body), t[2]) + fill(board, t[4])
    for n in range(1, FRETS + 1):
        x = inst.fret(n); out += fill(box(x - 1.1, -inst.half(x), x + 1.1, inst.half(x)), t[5])
    for n in MARKED:
        out += fill(unary_union(inlay_shapes(inst, n)), t[6])
    out += fill(box(-5, -inst.half(0), 0, inst.half(0)), t[6])
    for u in inst.pickups:
        hw = inst.half(u.x) + (1 if u.kind == "slim" else 5)
        shell = box(u.x - u.width / 2, -hw, u.x + u.width / 2, hw)
        out += fill(affinity.translate(shell, 4, 6).intersection(body), t[2]) + fill(shell, "#0a0e18" if u.kind != "slim" else t[8])
        if u.kind == "bar":
            out += "".join(fill(box(u.x + d - 1.8, -hw + 7, u.x + d + 1.8, hw - 7), t[7]) for d in (-u.width * 0.22, u.width * 0.22))
        else:
            for s in range(inst.strings):
                y = inst.string_y(s, u.x)
                spots = [(0, 0)] if u.kind == "slim" else [(-u.width * 0.23, 0), (u.width * 0.23, 0)] if u.kind == "pole" else [(0, -4.2), (0, 4.2)]
                out += "".join(fill(disc(u.x + dx, y + dy, 2.5), t[7]) for dx, dy in spots)
    b, hw = inst.scale, inst.half(inst.scale)
    base = box(b - 9, -hw - 4, b + 33, hw + 4)
    out += fill(affinity.translate(base, 4, 6).intersection(body), t[2]) + fill(base, t[8])
    w = inst.spacing(b) * 0.40
    for s in range(inst.strings):
        y = inst.string_y(s, b); out += fill(box(b - 5, y - w, b + 25 - 4 * s / inst.strings, y + w), t[7])
    for x, y, r in inst.knobs:
        out += fill(disc(x + 3, y + 5, r).intersection(body), t[2]) + fill(disc(x, y, r), t[8]) + fill(Polygon([(x - 1.2, y - 1), (x + 1.2, y - 1), (x + 1.2, y - r + 1), (x - 1.2, y - r + 1)]), FROST)
    for a in inst.tuners:
        out += fill(disc(*a.post, 4 if inst.strings == 9 else 6.5), t[7])
    for a in inst.tuners:
        s, end = a.string, b + 10
        colour = FROST if inst.key != "clean" else "#2c3a55"
        g = inst.gauge(s) * 0.86
        line = lambda x0, y0, x1, y1, c, w: f'<line x1="{x0:.1f}" y1="{y0:.1f}" x2="{x1:.1f}" y2="{y1:.1f}" stroke="{c}" stroke-width="{w:.2f}"/>'
        out += line(*a.post, 0, inst.string_y(s, 0), colour, g)
        if s not in moving:
            out += line(0, inst.string_y(s, 0), end, inst.string_y(s, end), colour, g)
            continue
        f, swing = moving[s]
        x0 = inst.fret(f); y0, y1 = inst.string_y(s, x0), inst.string_y(s, b)
        if f: out += line(0, inst.string_y(s, 0), x0, y0, colour, g)
        x = np.linspace(0, 1, 60)
        for sw, col in ((swing, "#1f6f63"), (swing * 0.45, ACCENT)):
            lens = np.r_[np.c_[x0 + x * (b - x0), y0 + x * (y1 - y0) - sw * np.sin(np.pi * x)], np.c_[x0 + x * (b - x0), y0 + x * (y1 - y0) + sw * np.sin(np.pi * x)][::-1]]
            out += fill(Polygon(lens).buffer(0.4), col, 'fill-opacity="0.85"')
        out += line(b, y1, end, y1, ACCENT, g)
        if f:
            xm = (inst.fret(f - 1) + x0) / 2; h = inst.spacing(xm) * 0.62
            wd = min(h * 1.25, (x0 - inst.fret(f - 1)) * 0.42)
            ym = inst.string_y(s, xm)
            out += fill(Polygon([(xm - wd, ym), (xm, ym - h), (xm + wd, ym), (xm, ym + h)]), ACCENT)
    return out
