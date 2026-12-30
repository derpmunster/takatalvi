"""Draws the sheets: python3 sheets.py [folder]. Needs numpy, scipy, Pillow, shapely and a Chrome."""
import base64, io, pathlib, sys
import look_a, look_b, look_c, shapes
from render import png
from shapes import all_instruments

HERE = pathlib.Path(__file__).parent
FROST, DIM, ACCENT = "#e8f0fa", "#8fa3c0", "#4df0b4"
FONT = "font-family='Inter, Segoe UI, Helvetica Neue, Arial, sans-serif'"
LOOKS = {
    "A": ("Lamplit", "A lit picture. Real materials under one cold lamp."),
    "B": ("Paper night", "A poster. Flat planes, hard edges, no texture."),
    "C": ("Frost engraving", "White lines on night. They swell where light falls."),
}
CHORDS = {9: {0: (3, 4.6), 1: (5, 3.6), 2: (5, 2.8)}, 5: {0: (3, 5.0), 1: (5, 4.0)}}
INSTRUMENTS = {i.key: i for i in all_instruments()}
store = {}


def text(x, y, s, size=12, colour=FROST, anchor="start", weight=400, extra=""):
    return f'<text x="{x:.1f}" y="{y:.1f}" {FONT} font-size="{size}" font-weight="{weight}" fill="{colour}" text-anchor="{anchor}" {extra}>{s}</text>'


def tuning(inst, size=10.5, colour=DIM, lit=()):
    """The note beside each string, at its tuning key."""
    out = ""
    for t in inst.tuners:
        x, y = t.peg
        out += text(x, y + (size + 7.5 if t.side > 0 else -9.5), inst.tuning[t.string], size, ACCENT if t.string in lit else colour, "middle", 500)
    return out


def picture(look, inst, moving=None, backdrop=True):
    moving = moving or {}
    if look == "A":
        key = (inst.key, tuple(sorted((s, f) for s, (f, _) in moving.items())))
        if key not in store:
            f = io.BytesIO(); look_a.draw(inst, {s: v[0] for s, v in moving.items()}).save(f, "PNG")
            store[key] = base64.b64encode(f.getvalue()).decode()
        lamp = ('<defs><radialGradient id="lamp"><stop offset="0" stop-color="#2c4166" stop-opacity=".85"/><stop offset=".55" stop-color="#16233d" stop-opacity=".5"/>'
                '<stop offset="1" stop-color="#0a1020" stop-opacity="0"/></radialGradient></defs><ellipse cx="640" cy="-20" rx="560" ry="235" fill="url(#lamp)"/>') if backdrop else ""
        a = look_a
        return lamp + (f'<image x="{a.X0}" y="{a.Y0}" width="{a.X1 - a.X0}" height="{a.Y1 - a.Y0}" href="data:image/png;base64,{store[key]}"/>') + (a.overlay(inst, moving) if moving else "")
    return (look_b if look == "B" else look_c).draw(inst, moving, backdrop)


def placed(look, inst, x, y, k, moving=None, **kw):
    return f'<g transform="translate({x:.1f} {y:.1f}) scale({k:.4f})">{picture(look, inst, moving, **kw)}{tuning(inst, lit=moving or ())}</g>'


def page(w, h, body):
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}"><rect width="{w}" height="{h}" fill="#080c17"/>{body}</svg>'


def sheet(look):
    name, line = LOOKS[look]
    w, rows, top = 2400, 470, 150
    out = text(60, 98, look, 76, FROST, weight=700) + text(136, 78, name, 34, FROST, weight=600) + text(136, 108, line, 20, DIM)
    for i, inst in enumerate(INSTRUMENTS.values()):
        x, y = (i % 2) * 1190 + 10, top + (i // 2) * rows
        lit = CHORDS[inst.strings] if inst.key in ("rhythm", "finger") else None
        out += placed(look, inst, x + 262 * 0.975 + 6, y + 250, 0.975, lit)
        out += text(x + 50, y + 44, inst.name, 24, FROST, weight=600) + text(x + 50, y + 70, inst.line, 17, DIM)
    return page(w, top + 3 * rows + 20, out), w, top + 3 * rows + 20


def overview():
    w, rows, top = 2400, 480, 24
    out = ""
    for i, (look, (name, line)) in enumerate(LOOKS.items()):
        y = top + i * rows
        out += f'<rect x="0" y="{y - 12}" width="{w}" height="1" fill="#24304a"/>' if i else ""
        out += text(56, y + 84, look, 84, FROST, weight=700) + text(136, y + 56, name, 36, FROST, weight=600) + text(136, y + 86, line, 20, DIM)
        out += placed(look, INSTRUMENTS["rhythm"], 266, y + 262, 0.985, CHORDS[9])
        out += placed(look, INSTRUMENTS["finger"], 266 + 1200, y + 262, 0.955, CHORDS[5])
    return page(w, top + 3 * rows, out), w, top + 3 * rows


PLAY = {0: (3, 4.4), 1: (5, 2.6), 2: (5, 1.5)}      # E1, B1, E2: the fifth is dying away


def play_view(look, w=1280, h=760):
    """The whole Play view with a power chord ringing."""
    inst = INSTRUMENTS["rhythm"]
    line, plate = "#22304c", "#0d1424"
    out = f'<rect width="{w}" height="52" fill="{plate}"/><rect y="52" width="{w}" height="1" fill="{line}"/>'
    out += text(24, 33, "TAKATALVI", 17, FROST, weight=700, extra='letter-spacing="3"')
    for i, t in enumerate(("Play", "Pedals", "Riffs", "Mix")):
        x = 236 + i * 84
        out += text(x, 32, t, 15, FROST if not i else DIM, "middle", 600 if not i else 500)
        if not i: out += f'<rect x="{x - 20}" y="49" width="40" height="3" rx="1.5" fill="{ACCENT}"/>'
    out += f'<rect x="{w / 2 + 20}" y="11" width="280" height="30" rx="6" fill="#131c30" stroke="{line}"/>' + text(w / 2 + 160, 31, "Black ice", 14, FROST, "middle", 600)
    for s, x in (("‹", w / 2 + 38), ("›", w / 2 + 282)): out += text(x, 32, s, 18, DIM, "middle")
    out += text(w - 176, 31, "Output", 12.5, DIM, "end") + f'<rect x="{w - 164}" y="22" width="140" height="5" rx="2.5" fill="#1a2540"/><rect x="{w - 164}" y="22" width="92" height="5" rx="2.5" fill="{ACCENT}"/>'
    # which instrument
    y0 = 84
    out += text(24, y0 + 6, inst.name, 21, FROST, weight=600) + text(24, y0 + 28, "Tight modern humbucker. Standard tuning", 13.5, DIM)
    for i, other in enumerate(INSTRUMENTS.values()):
        x = w - 24 - (6 - i) * 92; on = other.key == inst.key
        out += f'<rect x="{x}" y="{y0 - 14}" width="84" height="44" rx="6" fill="{"#16223a" if on else "none"}" stroke="{ACCENT if on else line}"/>'
        d = shapes.poly_path(other.body_poly().union(shapes.Polygon(other.neck())).union(shapes.Polygon(other.head)))
        out += f'<path transform="translate({x + 20} {y0 + 8}) scale(0.063)" d="{d}" fill="{FROST if on else "#5a6c8c"}"/>'
    # the instrument, as wide as the window
    k = min((w - 40) / 1185, (h - 300) / 392); cy = 134 + (h - 300) / 2 + 4
    ox = 250 * k + 14
    out += placed(look, inst, ox, cy, k, PLAY)
    for n in look_a.MARKED[:-1]:
        x = (inst.fret(n - 1) + inst.fret(n)) / 2
        out += text(ox + x * k, cy + (inst.half(x) + 15) * k, str(n), 11.5, DIM, "middle", 500)
    # what a strum plays
    y = h - 152
    out += f'<rect y="{y - 18}" width="{w}" height="{h - y + 18}" fill="{plate}"/><rect y="{y - 18}" width="{w}" height="1" fill="{line}"/>'
    out += text(24, y + 8, "A strum plays", 13, DIM)
    x = 24
    for s in ("C#5", "D5", "E5", "F#5", "G5", "A5"):
        on = s == "E5"; bw = 52
        out += f'<rect x="{x}" y="{y + 20}" width="{bw}" height="32" rx="6" fill="{"#123a36" if on else "#131c30"}" stroke="{ACCENT if on else line}"/>' + text(x + bw / 2, y + 41, s, 14, FROST if on else "#c3d0e2", "middle", 600)
        x += bw + 7
    out += text(24, y + 78, "Power chord", 13.5, FROST, weight=500) + text(118, y + 78, "in the preset's key", 13.5, DIM)
    for i, (s, sub) in enumerate((("Palm mute", "hold Shift"), ("Strum mode", "keys finger, S strikes"))):
        xx = 24 + i * 180
        out += f'<rect x="{xx}" y="{y + 94}" width="30" height="16" rx="8" fill="#1a2540" stroke="{line}"/><circle cx="{xx + 8}" cy="{y + 102}" r="5.5" fill="#6f83a6"/>' + text(xx + 38, y + 107, s, 13, FROST, weight=500)
    import math
    for i, (s, v) in enumerate((("Weight", 7), ("Bite", 5.5), ("Tight", 6), ("Palm", 8), ("Drive", 6.5), ("Machine", 2), ("Room", 1.5), ("Width", 9))):
        cx, cy2, r = w - 58 - (7 - i) * 98, y + 44, 25
        a0 = math.radians(135); a1 = a0 + math.radians(270) * v / 10; pt = lambda a, q: (cx + q * math.cos(a), cy2 + q * math.sin(a))
        arc = lambda a, b, c, sw: f'<path d="M{pt(a, r)[0]:.1f} {pt(a, r)[1]:.1f}A{r} {r} 0 {int(b - a > math.pi)} 1 {pt(b, r)[0]:.1f} {pt(b, r)[1]:.1f}" fill="none" stroke="{c}" stroke-width="{sw}" stroke-linecap="round"/>'
        out += arc(a0, a0 + math.radians(270), "#1f2b45", 3.5) + arc(a0, a1, "#b9c9e2", 3.5)
        out += f'<circle cx="{cx}" cy="{cy2}" r="17" fill="#18223a" stroke="#33456a"/><line x1="{pt(a1, 7)[0]:.1f}" y1="{pt(a1, 7)[1]:.1f}" x2="{pt(a1, 15)[0]:.1f}" y2="{pt(a1, 15)[1]:.1f}" stroke="{FROST}" stroke-width="2.4" stroke-linecap="round"/>'
        out += text(cx, y + 92, s, 13, FROST, "middle", 500) + text(cx, y + 109, f"{v:g}", 12, DIM, "middle")
    return page(w, h, out), w, h


if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else HERE
    wanted = sys.argv[2:]
    if not wanted or "play" in wanted:
        for look, scale in (("C", 2), ("A", 1), ("B", 1)):
            made = play_view(look)
            png(made[0], out / f"play-view-{look.lower()}.png", made[1], made[2], scale)
    if wanted == ["play"]: sys.exit()
    for name, made in [(f"sheet-{k.lower()}", sheet(k)) for k in LOOKS] + [("overview", overview())]:
        png(*[made[0], out / f"{name}.png", *made[1:]])
        print(name)
