"""Direction A, a lit picture. Every part has a height, a material and a light on it, worked out by this
file, so there is no photograph in it. The result is one picture per instrument, with clear surroundings."""
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from shapely.geometry import Polygon, box
from shapes import rounded, FRETS

S = 4                                   # pixels per millimetre while drawing; the result has half as many
X0, X1, Y0, Y1 = -262, 948, -222, 222   # the picture, in millimetres
W, H = (X1 - X0) * S, (Y1 - Y0) * S
LAMP = np.array([470.0, -430.0, 330.0], np.float32)      # where the cold lamp hangs, over the nut side of the body
RIM = np.array([0.35, 0.90, 0.25], np.float32); RIM /= np.linalg.norm(RIM)
KEY_COLOUR = np.array([0.90, 0.96, 1.0], np.float32)
RIM_COLOUR = np.array([0.34, 0.50, 0.78], np.float32)


def blur(a, mm):
    return nd.gaussian_filter(a, mm * S, truncate=2.5)


class Noise:
    def __init__(self, seed):
        self.r = np.random.default_rng(seed)

    def __call__(self, shape, wx, wy, octaves=4, gain=0.5):
        """Between about -1 and 1. wx and wy are the size of the coarsest grain in millimetres."""
        out, amp, total = np.zeros(shape, np.float32), 1.0, 0.0
        for _ in range(octaves):
            gy, gx = max(4, int(shape[0] / S / wy) + 3), max(4, int(shape[1] / S / wx) + 3)
            gy, gx = min(gy, shape[0]), min(gx, shape[1])
            g = self.r.normal(size=(gy, gx)).astype(np.float32)
            g = nd.zoom(g, (shape[0] / gy, shape[1] / gx), order=1 if gx * gy > 2e5 else 3)
            out[:g.shape[0], :g.shape[1]] += amp * g[:shape[0], :shape[1]]
            total += amp
            amp *= gain
            wx, wy = wx / 2, wy / 2
        return out / total


class Picture:
    def __init__(self, seed):
        self.c = np.zeros((H, W, 3), np.float32)
        self.a = np.zeros((H, W), np.float32)
        self.noise = Noise(seed)

    def crop(self, poly, pad=2):
        x0, y0, x1, y1 = poly.bounds
        i0, i1 = max(0, int((y0 - pad - Y0) * S)), min(H, int((y1 + pad - Y0) * S) + 1)
        j0, j1 = max(0, int((x0 - pad - X0) * S)), min(W, int((x1 + pad - X0) * S) + 1)
        return slice(i0, i1), slice(j0, j1)

    def mask(self, poly, at, pad=0):
        k = 2
        im = Image.new("L", ((at[1].stop - at[1].start) * k, (at[0].stop - at[0].start) * k))
        d = ImageDraw.Draw(im)
        put = lambda ring: [((x - X0) * S * k - at[1].start * k, (y - Y0) * S * k - at[0].start * k) for x, y in ring.coords]
        for g in getattr(poly, "geoms", [poly]):
            d.polygon(put(g.exterior), fill=255)
            for r in g.interiors:
                d.polygon(put(r), fill=0)
        return np.asarray(im.reduce(k), np.float32) / 255

    def shadow(self, poly, dx, dy, soft, strength):
        """What a raised part takes from the light behind it."""
        at = self.crop(poly, abs(dx) + abs(dy) + soft * 3)
        m = nd.shift(self.mask(poly, at), (dy * S, dx * S), order=1)
        self.c[at] *= (1 - strength * blur(m, soft))[..., None]

    def part(self, poly, height=None, albedo=(0.5, 0.5, 0.5), diffuse=1.0, gloss=0.2, sharp=20, metal=0.0, ambient=0.16, tint=None):
        """height(d, x, y): millimetres, d is how far inside the edge. albedo may be a picture too."""
        at = self.crop(poly)
        m = self.mask(poly, at)
        d = nd.distance_transform_edt(m > 0.5).astype(np.float32) / S
        yy, xx = np.mgrid[at[0], at[1]].astype(np.float32)
        xx, yy = xx / S + X0, yy / S + Y0
        h = height(d, xx, yy) if height else np.zeros_like(d)
        gy, gx = np.gradient(h, 1.0 / S)
        n = np.stack([-gx, -gy, np.ones_like(h)], -1)
        n /= np.linalg.norm(n, axis=-1, keepdims=True)
        to = LAMP - np.stack([xx, yy, h], -1)
        far = np.linalg.norm(to, axis=-1)
        to /= far[..., None]
        fall = (560.0 / far) ** 2
        light = np.clip((n * to).sum(-1), 0, 1) * fall
        to[..., 2] += 1.0
        to /= np.linalg.norm(to, axis=-1, keepdims=True)
        spec = np.clip((n * to).sum(-1), 0, 1) ** sharp * fall
        rim = np.clip(n @ RIM - 0.30, 0, 1)
        a = np.broadcast_to(np.asarray(albedo(d, xx, yy) if callable(albedo) else albedo, np.float32), h.shape + (3,))
        # a wide soft lamp overhead and a dim one from below, seen in polished parts
        ry = 2 * n[..., 2] * n[..., 1]
        rx = 2 * n[..., 2] * n[..., 0]
        lamp = np.exp(-((ry + 0.42) / 0.26) ** 2) * 1.15 + 0.35 * np.exp(-((ry - 0.55) / 0.2) ** 2) + 0.16 + 0.10 * rx
        dif = (ambient + diffuse * light)[..., None] * a * KEY_COLOUR + (rim * 0.9)[..., None] * (a + 0.02) * RIM_COLOUR
        met = (np.clip(lamp, 0, 2) * (0.35 + 0.65 * np.minimum(fall, 1.6)))[..., None] * a * KEY_COLOUR + (rim * 0.5)[..., None] * a * RIM_COLOUR
        g = np.broadcast_to(np.asarray(gloss(d, xx, yy) if callable(gloss) else gloss, np.float32), h.shape)
        col = dif * (1 - metal) + met * metal + (spec * g)[..., None] * KEY_COLOUR
        if tint is not None:
            col = tint(col, d, xx, yy)
        self.c[at] = self.c[at] * (1 - m[..., None]) + col * m[..., None]
        self.a[at] = np.maximum(self.a[at], m)
        return at, m, d, xx, yy

    def lines(self, at, segments, width):
        """Scratches: a height map with fine cuts."""
        im = Image.new("L", (at[1].stop - at[1].start, at[0].stop - at[0].start))
        dr = ImageDraw.Draw(im)
        for x0, y0, x1, y1, v in segments:
            dr.line([(x0 - X0) * S - at[1].start, (y0 - Y0) * S - at[0].start, (x1 - X0) * S - at[1].start, (y1 - Y0) * S - at[0].start],
                    fill=int(255 * v), width=width)
        return nd.gaussian_filter(np.asarray(im, np.float32) / 255, 0.6)

    def image(self):
        c = np.clip(self.c, 0, None) * 1.45
        c = c / (1 + 0.30 * c)                      # let the brightest places roll off
        c = np.clip(c, 0, 1) ** (1 / 2.0)
        rgba = np.dstack([c * self.a[..., None], self.a])
        rgba = rgba.reshape(H // 2, 2, W // 2, 2, 4).mean((1, 3))
        al = np.maximum(rgba[..., 3:], 1e-4)
        rgba[..., :3] = rgba[..., :3] / al
        return Image.fromarray((np.clip(rgba, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA")


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return np.asarray(a, np.float32) * (1 - t[..., None]) + np.asarray(b, np.float32) * t[..., None]


def disc(x, y, r, n=48):
    t = np.linspace(0, 2 * np.pi, n, endpoint=False)
    return Polygon(np.c_[x + r * np.cos(t), y + r * np.sin(t)])


# ---------------------------------------------------------------- materials of the bodies

def matte_black(p, poly):
    tooth = {}
    def height(d, x, y):
        tooth["n"] = p.noise(d.shape, 1.1, 1.1, 2)
        first = np.minimum(d, 13) * 0.72
        second = np.clip(d - 13, 0, 34) * 0.16
        return first + second + 0.028 * tooth["n"]
    def albedo(d, x, y):
        base = np.broadcast_to(np.array([0.0125, 0.0145, 0.019], np.float32), d.shape + (3,))
        edge = np.exp(-((d - 13) / 0.35) ** 2) + 0.7 * np.exp(-(d / 0.5) ** 2)     # where the finish is worn thin
        return base + (0.16 * edge * (0.65 + 0.5 * p.noise(d.shape, 40, 40, 3)))[..., None]
    p.part(poly, height, albedo, diffuse=1.2, gloss=0.10, sharp=24, ambient=0.30)


def raw_wood(p, poly, dark=(0.020, 0.012, 0.009), light=(0.150, 0.082, 0.046), rough=1.0, edge=13.0, planks=None):
    keep = {}
    x0, y0, x1, y1 = poly.bounds
    checks = []                 # cracks that follow the grain in from the sawn end
    for y, l in ((-128, 90), (-96, 46), (118, 120), (92, 60), (-20, 38)) if x1 > 700 else ((8, 40),):
        x, k, q = x1, y, p.noise.r
        while x > x1 - l:
            nx, nk = x - q.uniform(5, 14), k + q.normal(0, 1.1)
            checks.append((x, k, nx, nk, 0.35 + 0.65 * (nx - x1 + l) / l if nx > x1 - l else 0.3)); x, k = nx, nk
    def grain(d, x, y):
        w = p.noise(d.shape, 420, 90, 3) * 26 + p.noise(d.shape, 90, 16, 2) * 1.6
        v = y + w - 34 * np.exp(-((x - 770) / 92) ** 2 - ((y - 60) / 95) ** 2)     # one flame in the grain
        ring = 0.5 + 0.5 * np.sin(v * 0.33 + 2.6 * np.sin(v * 0.071) + 0.5 * np.sin(v * 0.9))
        fine = p.noise(d.shape, 70, 0.9, 3)
        pores = np.clip(p.noise(d.shape, 11, 0.42, 2) - 0.75, 0, 1)
        return ring ** 1.6, fine, pores
    def height(d, x, y):
        ring, fine, pores = keep["g"] = grain(d, x, y)
        body = np.sqrt(np.clip(1 - (1 - np.clip(d / edge, 0, 1)) ** 2, 0, 1)) * edge * 0.62
        chop = 2.4 * rough * p.noise(d.shape, 95, 95, 2)     # the adze has left it uneven
        step = 0
        if planks is not None:
            u = planks(x, y); f = u - np.floor(u)
            step = 1.25 * f + 0.0
            keep["seam"] = np.exp(-((f - 0.015) / 0.03) ** 2) + np.exp(-((f - 1) / 0.02) ** 2)
        if planks is None:
            keep["check"] = p.lines(p.crop(poly), checks, 3)
            step = -2.0 * keep["check"]
        return body + step + rough * (0.10 * ring + 0.07 * fine - 0.22 * pores) + chop
    def albedo(d, x, y):
        ring, fine, pores = keep["g"]
        t = np.clip(0.12 + 0.52 * ring + 0.30 * fine, 0, 1)
        c = mix(dark, light, t) * (1 - 0.6 * np.clip(pores * 2, 0, 1))[..., None]
        if planks is not None:
            u = np.floor(planks(x, y))
            c = c * (0.80 + 0.30 * np.abs(np.sin(u * 12.9898 + 1.3)))[..., None] * (1 - 0.75 * np.clip(keep["seam"], 0, 1))[..., None]
        else:   # the bark side is left on
            bark = smoothstep(9, 3, d + 2.2 * p.noise(d.shape, 14, 14, 3))
            c = c * (1 - 0.8 * np.clip(keep["check"], 0, 1))[..., None]
            c = c * (1 - bark)[..., None] + np.array([0.030, 0.024, 0.021], np.float32) * bark[..., None]
        return c
    p.part(poly, height, albedo, diffuse=1.25, gloss=0.05 if planks is None else 0.13, sharp=14 if planks is None else 26, ambient=0.22)


def frosted(p, poly):
    def height(d, x, y):
        t = np.clip(d / 34, 0, 1)
        return 15 * np.sqrt(1 - (1 - t) ** 2) + 0.035 * p.noise(d.shape, 1.3, 1.3, 2) + 0.35 * p.noise(d.shape, 90, 60, 3)
    def albedo(d, x, y):
        cloud = p.noise(d.shape, 120, 70, 5, 0.6)
        ice = np.clip(p.noise(d.shape, 9, 9, 4, 0.7) * 0.8 + 0.2 - d / 60, 0, 1)    # hoar grows from the edge
        c = mix((0.40, 0.47, 0.55), (0.62, 0.68, 0.74), np.clip(0.55 + 0.45 * cloud, 0, 1))
        return c + (0.22 * ice)[..., None]
    p.part(poly, height, albedo, diffuse=0.92, gloss=0.10, sharp=10, ambient=0.17)


def scarred_metal(p, poly, tone=(0.30, 0.325, 0.355), scars=170, hot=True, bevel=5):
    r = p.noise.r
    x0, y0, x1, y1 = poly.bounds
    cuts = []
    for _ in range(scars):
        x, y, a, l = r.uniform(x0, x1), r.uniform(y0, y1), r.normal(0.5, 0.35), r.gamma(1.6, 18)
        cuts.append((x, y, x + l * np.cos(a), y + l * np.sin(a), r.uniform(0.25, 1)))
    for k in range(9):      # one deep claw of parallel cuts
        x, y = 742 + 7 * k, 74 + 2.5 * k
        cuts += [(x, y, x + 46, y + 70, 1)] if k % 2 == 0 and hot else []
    keep = {}
    def height(d, x, y):
        at = p.crop(poly)
        keep["cuts"] = p.lines(at, cuts, 2)
        keep["brush"] = p.noise(d.shape, 90, 0.8, 3, 0.8)
        dents = np.clip(p.noise(d.shape, 22, 22, 2) - 0.9, 0, 1)
        return np.minimum(d, bevel) * 0.9 + 0.05 * keep["brush"] - 0.30 * keep["cuts"] - 1.0 * dents + 0.7 * p.noise(d.shape, 160, 90, 2)
    def albedo(d, x, y):
        grime = np.clip(p.noise(d.shape, 70, 50, 5, 0.65) * 0.9 + 0.15, 0, 1)
        c = np.broadcast_to(np.array(tone, np.float32), d.shape + (3,)) * (1.0 - 0.62 * grime)[..., None]
        return c * (1 + 0.18 * keep["brush"])[..., None] + (0.35 * keep["cuts"])[..., None]
    p.part(poly, height, albedo, diffuse=0.9, gloss=0.22, sharp=26, metal=0.62, ambient=0.18)


def circuit(p, inst):
    """The opening: a board with copper traces, chips and wires, sunk into the metal."""
    poly = Polygon(inst.panel)
    x0, y0, x1, y1 = poly.bounds
    r = np.random.default_rng(5)
    at, m, d, xx, yy = p.part(poly, None, (0.012, 0.030, 0.036), diffuse=1, ambient=0.5, gloss=0.0)
    copper = Image.new("L", (m.shape[1] * 2, m.shape[0] * 2)); dr = ImageDraw.Draw(copper)
    q = lambda x, y: ((x - X0) * S * 2 - at[1].start * 2, (y - Y0) * S * 2 - at[0].start * 2)
    for i in range(26):
        x, y = r.uniform(x0, x1), y0 + 4 + i * (y1 - y0 - 6) / 26
        pts = [(x, y)]
        for _ in range(r.integers(2, 5)):
            dx = r.uniform(14, 48); x += dx; pts.append((x, y))
            dy = r.choice([-1, 1]) * r.uniform(3, 9); x += abs(dy); y += dy; pts.append((x, y))
        dr.line([q(*a) for a in pts], fill=255, width=7)
        for a in (pts[0], pts[-1]):
            cx, cy = q(*a); dr.ellipse([cx - 11, cy - 11, cx + 11, cy + 11], fill=255); dr.ellipse([cx - 4, cy - 4, cx + 4, cy + 4], fill=0)
    cu = np.asarray(copper.reduce(2), np.float32) / 255 * m
    sheen = 0.55 + 0.45 * np.sin((xx + yy) * 0.05)
    p.c[at] = p.c[at] * (1 - 0.8 * cu[..., None]) + (cu * sheen)[..., None] * np.array([0.30, 0.150, 0.065], np.float32)
    steel, black = (0.42, 0.45, 0.50), (0.022, 0.024, 0.028)
    for cx, cy, cw, ch in ((700, -101, 34, 15), (752, -96, 18, 18), (812, -108, 22, 24), (648, -112, 16, 22)):
        chip = box(cx - cw / 2, cy - ch / 2, cx + cw / 2, cy + ch / 2)
        if not poly.buffer(-2).contains(chip): continue
        for k in range(int(cw / 3.2)):
            for sgn in (-1, 1):
                lx = cx - cw / 2 + 2 + k * 3.2
                p.part(box(lx, cy + sgn * (ch / 2 + 1.4) - 1.6, lx + 1.3, cy + sgn * (ch / 2 + 1.4) + 1.6), None, steel, metal=0.4)
        p.shadow(chip, 1.2, 1.8, 0.8, 0.7)
        p.part(chip, lambda d, x, y: np.minimum(d, 1.0) * 0.9, black, gloss=0.18, sharp=18, ambient=0.5)
    for cx, cy, cr in ((724, -88, 5), (738, -110, 4), (780, -88, 6), (838, -90, 6), (674, -88, 4.5), (686, -114, 3.5)):
        p.shadow(disc(cx, cy, cr), 1.6, 2.4, 1.0, 0.7)
        p.part(disc(cx, cy, cr), lambda d, x, y: np.minimum(d, 1.4) * 0.9, (0.11, 0.13, 0.17), gloss=0.4, sharp=18, metal=0.3)
    edge = np.exp(-d / 3.0) * m    # the metal's edge throws a shadow in from the light's side
    p.c[at] *= (1 - 0.55 * edge * (0.6 + 0.4 * ((yy - y0) < (y1 - yy))))[..., None]


# ---------------------------------------------------------------- hardware

STEEL, DARK_STEEL = (0.60, 0.65, 0.71), (0.13, 0.145, 0.165)


def screw(p, x, y, r, tone=STEEL, slot=0.6):
    p.shadow(disc(x, y, r), 0.6, 0.9, 0.6, 0.55)
    p.part(disc(x, y, r), lambda d, a, b: np.sqrt(np.clip(1 - (1 - np.clip(d / r, 0, 1)) ** 2, 0, 1)) * r * 0.35, tone, metal=0.75, gloss=0.3)
    c, s = np.cos(slot), np.sin(slot)
    hexagon = [(x + r * 0.5 * np.cos(t + slot), y + r * 0.5 * np.sin(t + slot)) for t in np.arange(6) * np.pi / 3]
    p.part(Polygon(hexagon), None, (0.015, 0.017, 0.02), ambient=0.5)


def neck_and_board(p, inst, wood=(0.016, 0.014, 0.015), fret=(0.42, 0.45, 0.49)):
    e = inst.board_end
    board = Polygon(inst.neck())
    p.shadow(board, 2.2, 5, 3.5, 0.65)
    def height(d, x, y):
        hw = inst.half(0) + (inst.half(e) - inst.half(0)) * x / e
        return -hw * 0.16 * (y / hw) ** 2 + np.minimum(d, 1.4) * 0.5 + 0.05 * p.noise(d.shape, 60, 0.7, 3)
    def albedo(d, x, y):
        g = p.noise(d.shape, 110, 1.2, 4, 0.6)
        return np.clip(np.array(wood, np.float32) * (1.25 + 0.75 * g)[..., None], 0.004, 1)
    p.part(board, height, albedo, diffuse=0.95, gloss=0.03, sharp=18, ambient=0.25)
    inlays(p, inst)
    for n in range(1, FRETS + 1):
        x = inst.fret(n); hw = inst.half(x) - 0.6
        wire = box(x - 1.25, -hw, x + 1.25, hw)
        p.shadow(wire, 0.9, 0.4, 0.5, 0.6)
        p.part(wire, lambda d, a, b, x=x: np.sqrt(np.clip(1.7 - (a - x) ** 2, 0, 9)) - 0.008 * b * b / 10, fret, metal=0.85, gloss=0.35, sharp=30)
    nut = box(-5, -inst.half(0), 0.6, inst.half(0))
    p.shadow(nut, 1.4, 1.2, 0.8, 0.6)
    p.part(nut, lambda d, x, y: np.minimum(d, 1.2) * 0.7, (0.40, 0.43, 0.46) if inst.key in ("clean", "finger") else (0.055, 0.06, 0.07), gloss=0.25)


def inlay_shapes(inst, n):
    """Our own marks, one kind for each instrument. They stand between fret n-1 and fret n."""
    a, b = inst.fret(n - 1), inst.fret(n)
    x, w, h = (a + b) / 2, b - a, inst.half((a + b) / 2)
    twice = n in (12, 24)
    k = inst.key
    if k == "rhythm":       # a splinter from the low side, two at the octave
        s = min(w * 0.30, 8)
        one = [Polygon([(x - s * 0.5, h - 2.5), (x + s * 0.9, h - 2.5), (x + s * 0.2, h - 27)])]
        return one + ([Polygon([(x - s * 0.9, -h + 2.5), (x + s * 0.5, -h + 2.5), (x - s * 0.2, -h + 27)])] if twice else [])
    if k == "heavy":        # axe cuts
        s = min(w * 0.12, 3)
        cut = lambda dx: Polygon([(x + dx - s, -13), (x + dx + s * 0.4, -15), (x + dx + s * 1.6, 13), (x + dx + s * 0.2, 15)])
        return [cut(-s * 2.2), cut(s * 1.6)] if twice else [cut(-s * 0.3)]
    if k == "clean":        # three grains of snow, five at the octave
        r = min(w * 0.13, 2.8)
        ys = (-24, -12, 0, 12, 24) if twice else (-9, 0, 9)
        return [disc(x + (r * 1.1 if i % 2 else -r * 1.1), y, r if i % 2 else r * 0.7) for i, y in enumerate(ys)]
    if k == "industrial":   # a machined slot with a gap
        s = min(w * 0.3, 7)
        bars = [box(x - s, h - 13, x + s, h - 10.4), box(x - s, h - 8.4, x + s * 0.2, h - 5.8)]
        return bars + ([box(x - s, -h + 5.8, x + s, -h + 8.4), box(x - s * 0.2, -h + 10.4, x + s, -h + 13)] if twice else [])
    if k == "finger":       # boat nails
        r = 2.3
        return [disc(x, y, r) for y in ((-18, -8, 8, 18) if twice else (-6, 6))]
    s = min(w * 0.34, 10)   # drive: a steel wedge
    one = [Polygon([(x - s, -4), (x + s, -7), (x + s, 7), (x - s, 4)])]
    return one if not twice else [Polygon([(x - s, dy - 3), (x + s, dy - 5.5), (x + s, dy + 5.5), (x - s, dy + 3)]) for dy in (-11, 11)]


MARKED = (3, 5, 7, 9, 12, 15, 17, 19, 21, 24)


def inlays(p, inst):
    tone = {"rhythm": (0.30, 0.34, 0.39), "heavy": (0.30, 0.21, 0.13), "clean": (0.66, 0.72, 0.78), "industrial": (0.38, 0.41, 0.45),
            "finger": (0.46, 0.29, 0.15), "drive": (0.42, 0.46, 0.50)}[inst.key]
    for n in MARKED:
        for s in inlay_shapes(inst, n):
            p.part(s, None, tone, diffuse=0.8, gloss=0.05, metal=0.35 if inst.key in ("industrial", "finger", "drive") else 0.0)


def pickup(p, inst, u):
    hw = inst.half(u.x) + (1 if u.kind == "slim" else 5)
    shell = Polygon(rounded([(u.x - u.width / 2, -hw, 4), (u.x + u.width / 2, -hw, 4), (u.x + u.width / 2, hw, 4), (u.x - u.width / 2, hw, 4)]))
    p.shadow(shell, 2.5, 4, 2.2, 0.75)
    if u.kind == "slim":
        p.part(shell, lambda d, x, y: np.minimum(d, 2.5) * 0.7, (0.30, 0.34, 0.39), gloss=0.35, sharp=24, metal=0.55)
        for s in range(inst.strings):
            p.part(disc(u.x, inst.string_y(s, u.x), 2.2), lambda d, x, y: np.minimum(d, 0.7) * 0.6, STEEL, metal=0.8)
        return
    p.part(shell, lambda d, x, y: np.minimum(d, 2.2) * 0.8 + 0.02 * p.noise(d.shape, 1, 1, 1), (0.017, 0.018, 0.021), gloss=0.12, sharp=14, ambient=0.6)
    if u.kind == "bar":
        for dx in (-u.width * 0.22, u.width * 0.22):
            p.part(box(u.x + dx - 1.7, -hw + 7, u.x + dx + 1.7, hw - 7), lambda d, x, y: np.minimum(d, 1) * 0.8, (0.52, 0.56, 0.62), metal=0.8, gloss=0.3)
    elif u.kind == "pole":
        for s in range(inst.strings):
            for dx in (-u.width * 0.23, u.width * 0.23):
                screw(p, u.x + dx, inst.string_y(s, u.x + dx), 3.1, (0.46, 0.42, 0.36), 0.5 + s)
    else:
        for s in range(inst.strings):
            for dy in (-4.2, 4.2):
                p.part(disc(u.x, inst.string_y(s, u.x) + dy, 2.7), lambda d, x, y: np.minimum(d, 0.9) * 0.7, STEEL, metal=0.8)
    for y in (-hw + 3.6, hw - 3.6):
        screw(p, u.x, y, 1.9, DARK_STEEL)


def bridge(p, inst):
    b = inst.scale; hw = inst.half(b)
    dark = inst.key in ("rhythm", "drive", "heavy")
    tone = DARK_STEEL if dark else (0.50, 0.54, 0.60)
    base = Polygon(rounded([(b - 9, -hw - 4, 3), (b + 33, -hw - 4, 3), (b + 33, hw + 4, 3), (b - 9, hw + 4, 3)]))
    p.shadow(base, 3, 5, 3, 0.7)
    p.part(base, lambda d, x, y: np.minimum(d, 2.2) * 0.8 + 0.03 * p.noise(d.shape, 40, 0.6, 2), tone, metal=0.6, gloss=0.2)
    w = inst.spacing(b) * 0.43
    for s in range(inst.strings):
        y = inst.string_y(s, b)
        back = 25 - 4 * s / (inst.strings - 1)
        sad = Polygon(rounded([(b - 5, y - w, 1.2), (b + back, y - w, 1.2), (b + back, y + w, 1.2), (b - 5, y + w, 1.2)]))
        p.shadow(sad, 1.0, 1.6, 0.9, 0.7)
        p.part(sad, lambda d, x, a: np.minimum(d, 1.3) * 0.9 - 0.10 * np.clip(x - b, 0, 99), tuple(1.25 * v for v in tone), metal=0.72, gloss=0.3)
        screw(p, b + back - 6, y, min(2.5, w * 0.55), STEEL, s * 0.7)
    for y in (-hw - 0.4, hw + 0.4):
        screw(p, b + 28.5, y * 0.985, 1.7, STEEL)


def knob(p, x, y, r, tone):
    p.shadow(disc(x, y, r), 3, 5, 2.5, 0.75)
    a = np.linspace(0, 2 * np.pi, 180, endpoint=False)
    grip = Polygon(np.c_[x + (r + 0.45 * np.cos(30 * a)) * np.cos(a), y + (r + 0.45 * np.cos(30 * a)) * np.sin(a)])
    p.part(grip, lambda d, u, v: np.minimum(d, 2.4) * 1.0, tone, metal=0.55, gloss=0.2)
    p.part(disc(x, y, r * 0.72), lambda d, u, v: np.minimum(d, 0.9) * 0.6 - 0.02 * ((u - x) ** 2 + (v - y) ** 2) / r, tuple(1.15 * t for t in tone), metal=0.55, gloss=0.25)
    t = -2.0
    p.part(Polygon([(x + r * 0.30 * np.cos(t) + s * 0.55 * np.sin(t) + q * r * 0.62 * np.cos(t), y + r * 0.30 * np.sin(t) - s * 0.55 * np.cos(t) + q * r * 0.62 * np.sin(t))
                    for s, q in ((-1, 0), (1, 0), (1, 1), (-1, 1))]).buffer(0.1), None, (0.75, 0.8, 0.85), ambient=0.6)


def tuners(p, inst, tone):
    for t in inst.tuners:       # the keys are under the head, so they come first
        (x0, y0), (x1, y1) = t.post, t.peg
        p.part(Polygon([(x0 - 1.6, y0), (x0 + 1.6, y0), (x1 + 1.6, y1), (x1 - 1.6, y1)]), lambda d, x, y: np.minimum(d, 1.6), tone, metal=0.7, gloss=0.2)
        w, h = (6.6, 5.2) if inst.strings == 9 else (9.5, 7)
        key = Polygon(rounded([(x1 - w, y1 - h, 3), (x1 + w, y1 - h, 3), (x1 + w * 0.8, y1 + h, 3), (x1 - w * 0.8, y1 + h, 3)])) if t.side > 0 else \
            Polygon(rounded([(x1 - w * 0.8, y1 - h, 3), (x1 + w * 0.8, y1 - h, 3), (x1 + w, y1 + h, 3), (x1 - w, y1 + h, 3)]))
        p.part(key, lambda d, x, y: np.sqrt(np.clip(1 - (1 - np.clip(d / 4, 0, 1)) ** 2, 0, 1)) * 2.4, tone, metal=0.7, gloss=0.3)


def posts(p, inst):
    r = 3.9 if inst.strings == 9 else 6.2
    for t in inst.tuners:
        x, y = t.post
        p.shadow(disc(x, y, r), 1.4, 2.0, 1.2, 0.7)
        p.part(disc(x, y, r), lambda d, u, v: np.minimum(d, 1.2) * 0.9, (0.30, 0.33, 0.37), metal=0.75, gloss=0.3)
        p.part(disc(x, y, r * 0.52), lambda d, u, v: np.minimum(d, 1.0) * 0.8, STEEL, metal=0.8, gloss=0.3)


def strings(p, inst, left_out=()):
    for t in inst.tuners:
        s = t.string; g = inst.gauge(s); wound = g > 1.15
        end = inst.scale + 14
        a, b, c = np.array(t.post), np.array([0, inst.string_y(s, 0)]), np.array([end, inst.string_y(s, end)])
        if s in left_out:       # it moves, so the window draws it
            b, c = np.array([inst.fret(left_out[s]), inst.string_y(s, inst.fret(left_out[s]))]), None
        for u, v in ((a, b), (b, c)) if c is not None else ((a, np.array([0, inst.string_y(s, 0)])), (np.array([0, inst.string_y(s, 0)]), b)):
            if np.hypot(*(v - u)) < 1: continue
            n = np.array([-(v - u)[1], (v - u)[0]]); n = n / np.hypot(*n) * g / 2
            poly = Polygon([u + n, v + n, v - n, u - n])
            p.shadow(poly, 1.5, 3.0, 0.7, 0.55)
            def height(d, x, y, u=u, v=v):
                off = ((y - u[1]) * (v - u)[0] - (x - u[0]) * (v - u)[1]) / np.hypot(*(v - u))
                h = np.sqrt(np.clip((g / 2 + 0.05) ** 2 - off ** 2, 0, 99))
                return h + (0.16 * np.sin(x * 2 * np.pi / 0.95) if wound else 0)
            p.part(poly, height, (0.62, 0.62, 0.62) if wound else (0.80, 0.84, 0.88), metal=0.9, gloss=0.35, sharp=24, ambient=0.3)


# ---------------------------------------------------------------- the six

def draw(inst, left_out=()):
    p = Picture({"rhythm": 3, "heavy": 8, "clean": 4, "industrial": 6, "finger": 11, "drive": 2}[inst.key])
    body, head = inst.body_poly(), Polygon(inst.head)
    k = inst.key
    tone = {"rhythm": DARK_STEEL, "heavy": (0.20, 0.17, 0.14), "clean": (0.55, 0.60, 0.66), "industrial": (0.36, 0.39, 0.43),
            "finger": (0.42, 0.33, 0.22), "drive": (0.45, 0.49, 0.54)}[k]
    if k == "industrial":
        head = head.difference(Polygon(rounded([(-60, -9, 2), (-122, -9, 2), (-128, -3, 2), (-128, 3, 2), (-122, 9, 2), (-60, 9, 2)])))
        body = body.difference(Polygon(inst.panel).buffer(-3))
    tuners(p, inst, tone)
    if k == "industrial":
        circuit(p, inst)
    for poly in (body, head):
        if k == "rhythm": matte_black(p, poly)
        elif k == "heavy": raw_wood(p, poly)
        elif k == "clean": frosted(p, poly)
        elif k == "industrial": scarred_metal(p, poly)
        elif k == "finger":
            half = lambda x: 134 * np.sqrt(np.clip(1 - np.clip((x - 660) / 272, 0, 1) ** 2.3, 0.0004, 1)) + 4
            raw_wood(p, poly, (0.060, 0.026, 0.013), (0.300, 0.125, 0.052), rough=0.45, edge=10,
                     planks=(lambda x, y: (y - 3) / half(x) * 4.5 + 9.5) if poly is body else (lambda x, y: y / 9.5 + 20.5))
        else: matte_black(p, poly)
    if k == "industrial":
        for x, y in ((612, -126), (846, -126), (578, 150), (846, 150), (450, 92), (556, 128), (870, -40), (870, 78), (668, 130)):
            screw(p, x, y, 4.2, (0.40, 0.42, 0.45), x)
    if inst.plate is not None:
        plate = Polygon(inst.plate)
        p.shadow(plate, 2.5, 4, 2, 0.7)
        scarred_metal(p, plate, (0.42, 0.455, 0.50), 46, hot=False, bevel=2.4)
        for x, y in ((784, -118), (866, -78), (866, 82), (802, 118), (752, 118), (736, -40)):
            screw(p, x, y, 4.6, (0.50, 0.54, 0.58), x)
    neck_and_board(p, inst, {"heavy": (0.030, 0.018, 0.012), "finger": (0.036, 0.018, 0.010), "clean": (0.060, 0.046, 0.038)}.get(k, (0.014, 0.014, 0.016)))
    for u in inst.pickups:
        pickup(p, inst, u)
    bridge(p, inst)
    for x, y, r in inst.knobs:
        knob(p, x, y, r, {"clean": (0.55, 0.60, 0.65), "finger": (0.07, 0.045, 0.03), "industrial": (0.30, 0.32, 0.35)}.get(k, (0.05, 0.054, 0.062)))
    posts(p, inst)
    strings(p, inst, left_out)
    return p.image()


def overlay(inst, moving):
    """Moving strings and lit places in light. The window draws these live over the picture."""
    out = ('<defs><filter id="glow" x="-20%" y="-300%" width="140%" height="700%"><feGaussianBlur stdDeviation="3.2"/></filter>'
           '<radialGradient id="spot"><stop offset="0" stop-color="#eafff8"/><stop offset=".35" stop-color="#7dffd2"/><stop offset="1" stop-color="#4df0b4" stop-opacity="0"/></radialGradient></defs>')
    b = inst.scale
    for s, (f, swing) in moving.items():
        x0 = inst.fret(f); y0, y1, g = inst.string_y(s, x0), inst.string_y(s, b), inst.gauge(s)
        x = np.linspace(0, 1, 60); ys = y0 + x * (y1 - y0); xs = x0 + x * (b - x0); bow = np.sin(np.pi * x)
        lens = lambda k: "M" + "L".join(f"{u:.1f} {v:.1f}" for u, v in np.r_[np.c_[xs, ys - k * bow - g * 0.3], np.c_[xs, ys + k * bow + g * 0.3][::-1]]) + "Z"
        edge = lambda k: "M" + "L".join(f"{u:.1f} {v:.1f}" for u, v in np.c_[xs, ys + k * bow])
        out += f'<path d="{lens(swing)}" fill="#4df0b4" opacity=".34" filter="url(#glow)"/><path d="{lens(swing)}" fill="#4df0b4" opacity=".20"/>'
        for k, o in ((-1, .95), (-.5, .35), (0, .3), (.5, .35), (1, .95)):
            out += f'<path d="{edge(k * swing)}" fill="none" stroke="#e6fff6" stroke-width="{g * .42:.2f}" opacity="{o}"/>'
        out += f'<path d="M{b} {y1:.1f}L{b + 14} {inst.string_y(s, b + 14):.1f}" stroke="#e6fff6" stroke-width="{g * .8:.2f}"/>'
        if f:
            xm = (inst.fret(f - 1) + x0) / 2
            out += f'<circle cx="{xm:.1f}" cy="{inst.string_y(s, xm):.1f}" r="{inst.spacing(xm) * 1.25:.1f}" fill="url(#spot)"/>'
    return out


if __name__ == "__main__":
    import sys, time
    from shapes import all_instruments
    for i in all_instruments():
        if len(sys.argv) < 2 or i.key in sys.argv[1:]:
            t = time.time()
            draw(i).save(f"/tmp/a_{i.key}.png")
            print(i.key, round(time.time() - t, 1), "s")
