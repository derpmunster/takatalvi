"""The six instruments as plain geometry, in millimetres. Every direction draws from this file, so the
picture stays truthful in all of them: strings, frets, pickups and tuning come from here.

x runs along the strings from the nut (0) to the bridge (scale). y is 0 on the centre line and grows
towards the lowest string, so the lowest string is at the bottom, as in tab."""
from dataclasses import dataclass, field
import numpy as np
from shapely.geometry import Polygon, LineString, Point, box
from shapely.ops import unary_union

GUITAR = ["C#1", "F#1", "B1", "E2", "A2", "D3", "G3", "B3", "E4"]
BASS = ["B0", "E1", "A1", "D2", "G2"]
FRETS = 24


def rounded(points):
    """A closed outline from (x, y, radius) corners. Radius 0 is a sharp corner."""
    out, n = [], len(points)
    for i, (x, y, r) in enumerate(points):
        p = np.array([x, y], float)
        a = np.array(points[i - 1][:2], float) - p
        b = np.array(points[(i + 1) % n][:2], float) - p
        la, lb = np.hypot(*a), np.hypot(*b)
        if r <= 0:
            out.append(p)
            continue
        half = np.arccos(np.clip(a @ b / la / lb, -1, 1)) / 2
        t = min(r / np.tan(half), 0.48 * la, 0.48 * lb)
        p0, p1 = p + a / la * t, p + b / lb * t
        steps = max(4, int((np.pi - 2 * half) / 0.09))
        for s in np.linspace(0, 1, steps):  # a conic keeps the curve tight in the corner
            w = np.cos(np.pi / 2 - half) if half < np.pi / 2 else 1.0
            k = (1 - s) ** 2 + 2 * w * s * (1 - s) + s ** 2
            out.append(((1 - s) ** 2 * p0 + 2 * w * s * (1 - s) * p + s ** 2 * p1) / k)
    return np.array(out)


def smooth(points, steps=22):
    """A closed curve through the points (centripetal Catmull-Rom)."""
    p = np.array(points, float)
    n, out = len(p), []
    for i in range(n):
        p0, p1, p2, p3 = p[i - 1], p[i], p[(i + 1) % n], p[(i + 2) % n]
        t0 = 0.0
        t1 = t0 + np.hypot(*(p1 - p0)) ** 0.5
        t2 = t1 + np.hypot(*(p2 - p1)) ** 0.5
        t3 = t2 + np.hypot(*(p3 - p2)) ** 0.5
        for t in np.linspace(t1, t2, steps, endpoint=False):
            a1 = (t1 - t) / (t1 - t0) * p0 + (t - t0) / (t1 - t0) * p1
            a2 = (t2 - t) / (t2 - t1) * p1 + (t - t1) / (t2 - t1) * p2
            a3 = (t3 - t) / (t3 - t2) * p2 + (t - t2) / (t3 - t2) * p3
            b1 = (t2 - t) / (t2 - t0) * a1 + (t - t0) / (t2 - t0) * a2
            b2 = (t3 - t) / (t3 - t1) * a2 + (t - t1) / (t3 - t1) * a3
            out.append((t2 - t) / (t2 - t1) * b1 + (t - t1) / (t2 - t1) * b2)
    return np.array(out)


@dataclass
class Pickup:
    x: float            # middle, from the nut
    kind: str           # bar (humbucker with blades), pole (humbucker with screws), slim, block
    active: bool = True
    width: float = 38.0


@dataclass
class Tuner:
    string: int
    post: tuple
    peg: tuple
    side: int           # +1 below, -1 above


@dataclass
class Instrument:
    key: str
    name: str
    line: str           # one line for the sheets
    tuning: list
    scale: float
    nut: float          # string spacing at the nut and at the bridge
    bridge: float
    body: np.ndarray
    head: np.ndarray
    tuners: list
    pickups: list
    holes: list = field(default_factory=list)
    panel: np.ndarray = None    # an opening with the circuit under it
    plate: np.ndarray = None    # a steel plate screwed on top
    knobs: list = field(default_factory=list)
    heel: float = 0.0
    bridge_kind: str = "plate"
    gauges: tuple = (3.1, 1.0)
    margin: float = 5.5

    def __post_init__(self):
        """The keys stand just outside the head, wherever its edge is."""
        head = Polygon(self.head)
        for t in self.tuners:
            x = t.peg[0]
            hit = head.intersection(LineString([(x, t.post[1]), (x, t.post[1] + 200 * t.side)]))
            t.peg = (x, (hit.bounds[3] if t.side > 0 else hit.bounds[1]) + t.side * 8.5)

    @property
    def strings(self):
        return len(self.tuning)

    def fret(self, n):
        return self.scale * (1 - 2 ** (-n / 12))

    def spacing(self, x):
        return self.nut + (self.bridge - self.nut) * x / self.scale

    def string_y(self, s, x):
        """String 0 is the lowest and lies at the bottom."""
        return ((self.strings - 1) / 2 - s) * self.spacing(x)

    def half(self, x):
        return (self.strings - 1) / 2 * self.spacing(x) + self.margin

    @property
    def board_end(self):
        return self.fret(FRETS) + 7

    def neck(self):
        e = self.board_end
        return np.array([(0, -self.half(0)), (e, -self.half(e)), (e, self.half(e)), (0, self.half(0))])

    def body_poly(self):
        p = Polygon(self.body)
        e = self.board_end
        p = p.union(box(e - 26, -self.half(e), e + 34, self.half(e)))  # the neck goes on under the board
        for h in self.holes:
            p = p.difference(Polygon(h))
        return p

    def gauge(self, s):
        t = s / (self.strings - 1)
        return self.gauges[0] * (self.gauges[1] / self.gauges[0]) ** t


def in_line(nut, n, first, pitch, reach, side=1, lean=0.0, start=0.0):
    """All tuners on one side; the string nearest that side takes the tuner nearest the nut."""
    out = []
    for i in range(n):
        s = i if side > 0 else n - 1 - i
        y0 = ((n - 1) / 2 - s) * nut
        x = -(first + i * pitch)
        y = y0 + lean * (-x) + start
        out.append(Tuner(s, (x, y), (x - 3, y + side * reach), side))
    return out


def split(nut, n, low, first, pitch, reach, fan=0.03):
    """`low` tuners below for the lowest strings, the others above."""
    out = []
    for i in range(n):
        if i < low:
            side, k = 1, i
        else:
            side, k = -1, n - 1 - i
        y0 = ((n - 1) / 2 - i) * nut
        x = -(first + k * pitch)
        out.append(Tuner(i, (x, y0 * (1 + fan * -x / 100)), (x - 2, y0 * (1 + fan * -x / 100) + side * reach), side))
    return out


def rhythm():
    body = rounded([
        (562, -50, 7), (528, -112, 2.5), (700, -152, 22), (806, -132, 12), (918, -36, 3),
        (850, 52, 26), (812, 150, 9), (676, 122, 120), (556, 156, 26), (412, 122, 2.5), (530, 56, 12)])
    head = rounded([
        (2, -40, 0), (-60, -41, 40), (-214, -62, 2.5), (-226, -46, 3), (-190, -12, 20), (-42, 47, 8), (2, 40, 0)])
    return Instrument(
        "rhythm", "Rhythm guitar", "Slim, sharp, matte black", GUITAR, 711, 8.6, 11.9, body, head,
        in_line(8.6, 9, 19, 22.4, 23, 1, lean=-0.03),
        [Pickup(664, "bar")], knobs=[(786, 92, 10)], bridge_kind="saddles")


def heavy():
    body = rounded([
        (560, -54, 16), (532, -126, 24), (596, -184, 34), (806, -192, 30), (868, -150, 18), (886, 40, 60),
        (872, 156, 18), (812, 196, 30), (640, 180, 200), (540, 190, 60), (452, 128, 30), (520, 58, 26)])
    head = rounded([
        (2, -40, 0), (-14, -54, 14), (-120, -60, 60), (-168, -44, 10), (-178, 34, 10), (-120, 62, 60),
        (-14, 54, 14), (2, 40, 0)])
    return Instrument(
        "heavy", "Heavy guitar", "Wide, thick, raw dark wood", GUITAR, 711, 8.6, 11.9, body, head,
        split(8.6, 9, 5, 30, 31, 30, fan=0.06),
        [Pickup(662, "pole", width=44)], knobs=[(778, 128, 13), (822, 110, 13)], bridge_kind="block")


def clean():
    body = smooth([
        (566, -54), (552, -92), (572, -132), (640, -152), (752, -164), (850, -132), (893, -44), (876, 58),
        (806, 142), (700, 168), (598, 146), (520, 140), (450, 118), (446, 84), (510, 58), (560, 52)])
    head = smooth([
        (2, -40), (-30, -53), (-96, -57), (-166, -45), (-196, -4), (-172, 42), (-96, 56), (-30, 53), (2, 40), (6, 0)])
    hole = smooth([(772, 84), (806, 62), (836, 60), (838, 82), (812, 108), (780, 112)])
    return Instrument(
        "clean", "Clean guitar", "Pale, frosted", GUITAR, 711, 8.6, 11.9, body, head,
        split(8.6, 9, 5, 28, 31, 31, fan=0.06),
        [Pickup(570, "slim", False, 17), Pickup(668, "slim", True, 17)], holes=[hole],
        knobs=[(728, 128, 9), (692, 136, 9)], bridge_kind="bar")


def industrial():
    body = rounded([
        (560, -52, 3), (560, -118, 4), (600, -158, 4), (668, -158, 3), (680, -146, 3), (770, -146, 3), (782, -158, 3),
        (842, -158, 4), (884, -116, 4), (884, -30, 3), (866, -12, 3), (866, 50, 3), (884, 68, 3), (884, 128, 4),
        (846, 166, 4), (560, 166, 4), (536, 142, 4), (468, 142, 4), (430, 104, 4), (430, 74, 4), (520, 54, 3)])
    head = rounded([
        (2, -40, 0), (-16, -56, 3), (-150, -56, 3), (-176, -30, 3), (-176, 30, 3), (-150, 56, 3), (-16, 56, 3), (2, 40, 0)])
    slot = rounded([(584, 92, 3), (596, 80, 3), (640, 80, 3), (652, 92, 3), (652, 134, 3), (640, 146, 3), (596, 146, 3), (584, 134, 3)])
    return Instrument(
        "industrial", "Industrial guitar", "Scarred metal, exposed circuitry", GUITAR, 711, 8.6, 11.9, body, head,
        split(8.6, 9, 5, 30, 30, 30, fan=0.06),
        [Pickup(662, "bar")], holes=[slot], knobs=[(806, 112, 9), (838, 112, 9)], bridge_kind="machined",
        panel=rounded([(622, -138, 3), (656, -138, 3), (670, -124, 3), (780, -124, 3), (794, -138, 3), (832, -138, 3),
                       (862, -108, 3), (862, -76, 3), (636, -76, 3), (622, -90, 3)]))


def finger_bass():
    body = smooth([
        (598, -42), (566, -62), (520, -98), (530, -118), (600, -122), (700, -134), (800, -122), (880, -70), (926, 6),
        (888, 78), (800, 126), (700, 134), (600, 132), (500, 142), (404, 120), (398, 102), (480, 78), (580, 46)])
    head = smooth([
        (2, -31), (-26, -40), (-80, -46), (-150, -34), (-196, 2), (-160, 34), (-80, 46), (-26, 40), (2, 31), (5, 0)])
    return Instrument(
        "finger", "Finger bass", "Five strings, dark wood", BASS, 760, 12.2, 17.6, body, head,
        split(12.2, 5, 3, 36, 46, 34, fan=0.03),
        [Pickup(664, "block", width=34)], knobs=[(806, 88, 11), (842, 62, 11)], bridge_kind="block", gauges=(4.2, 2.2), margin=6.5)


def drive_bass():
    body = rounded([
        (604, -44, 6), (576, -118, 5), (640, -146, 6), (770, -146, 6), (890, -92, 6), (890, -26, 4), (872, -8, 4),
        (872, 26, 4), (890, 44, 4), (890, 96, 6), (800, 142, 6), (560, 142, 30), (452, 128, 5), (416, 86, 5), (560, 48, 14)])
    head = rounded([
        (2, -31, 0), (-30, -40, 6), (-206, -50, 4), (-222, -32, 4), (-190, 4, 6), (-30, 42, 6), (2, 31, 0)])
    return Instrument(
        "drive", "Drive bass", "Five strings, black and steel", BASS, 760, 12.2, 17.6, body, head,
        in_line(12.2, 5, 30, 37, 27, 1, lean=-0.03),
        [Pickup(690, "bar", width=40)], knobs=[(828, 88, 11)], bridge_kind="machined", gauges=(4.2, 2.2), margin=6.5,
        plate=rounded([(770, -136, 4), (880, -86, 4), (880, -30, 3), (862, -12, 3), (862, 30, 3), (880, 48, 3), (880, 90, 4),
                       (798, 132, 4), (742, 132, 4), (706, 62, 30), (724, -50, 30)]))


ALL = [rhythm, heavy, clean, industrial, finger_bass, drive_bass]


def all_instruments():
    return [f() for f in ALL]


def path(points, close=True):
    return "M" + "L".join(f"{x:.2f} {y:.2f}" for x, y in points) + ("Z" if close else "")


def poly_path(p):
    """SVG path of a shapely polygon or collection of polygons."""
    if p.is_empty:
        return ""
    if p.geom_type == "Polygon":
        return "".join(path(np.array(r.coords)[:-1]) for r in [p.exterior, *p.interiors])
    return "".join(poly_path(g) for g in getattr(p, "geoms", []) if g.geom_type in ("Polygon", "MultiPolygon"))
