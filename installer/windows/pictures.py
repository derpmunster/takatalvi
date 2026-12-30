#!/usr/bin/env python3
"""The program's icon and the installer's pictures, from the plugin's own drawing of the skull guitar.

    TKT_ONLY="skull alone" TKT_UI_PICTURES=/tmp/looks build/tests/TakatalviUiTests playview
    python3 installer/windows/pictures.py /tmp/looks/skull-alone.png

Writes takatalvi.ico and .png, and wizard-*.png and corner-*.png in the sizes that Inno Setup chooses from. Needs Pillow."""
import math, os, random, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "pictures")
NIGHT, INK, LINE, SPARK = (8, 12, 23), (220, 232, 246), (22, 32, 66), (77, 240, 180)

guitar = Image.open(sys.argv[1]).convert("RGBA").rotate(90, expand=True)  # the skull is on top, the neck hangs down
W, H = guitar.size


def iris(left):
    """The shape inside one eye's thin blue line, as points in the drawing."""
    half = guitar.crop((0 if left else W // 2, 0, W // 2 if left else W, W))
    r, g, b, a = half.split()
    blue = ImageChops.subtract(b, r).point(lambda v: 255 if v > 50 else 0)
    blue = ImageChops.darker(blue, a).filter(ImageFilter.MedianFilter(3))
    x0, y0, x1, y1 = blue.getbbox()
    ends = []
    for y in range(y0, y1):
        row = blue.crop((0, y, blue.width, y + 1)).getbbox()
        if row: ends.append((row[0], row[2], y))
    shift = 0 if left else W // 2
    return [(l + shift, y) for l, _, y in ends] + [(r + shift, y) for _, r, y in reversed(ends)]


IRISES = [iris(True), iris(False)]


def eyes(picture, at, scale):
    """The irises alight, as when the guitar is played."""
    glow = Image.new("RGBA", picture.size, SPARK + (0,))
    draw = ImageDraw.Draw(glow)
    for points in IRISES:
        draw.polygon([(at[0] + x * scale, at[1] + y * scale) for x, y in points], fill=SPARK + (255,))
    halo = glow.filter(ImageFilter.GaussianBlur(0.03 * W * scale))
    picture.alpha_composite(halo)
    picture.alpha_composite(glow)


def icon(size):
    big = 1024
    picture = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(picture).rounded_rectangle((0, 0, big - 1, big - 1), 200, fill=NIGHT + (255,))
    face = guitar.crop((0, 0, W, int(1.32 * W)))
    scale = 0.80 * big / W if size > 40 else 0.94 * big / W  # small ones show less of the jaw
    face = face.resize((round(face.width * scale), round(face.height * scale)), Image.LANCZOS)
    at = ((big - face.width) // 2, 60 if size > 40 else 30)
    picture.alpha_composite(face.crop((0, 0, face.width, min(face.height, big - at[1]))), at)
    eyes(picture, at, scale)
    shape = Image.new("L", (big, big), 0)
    ImageDraw.Draw(shape).rounded_rectangle((0, 0, big - 1, big - 1), 200, fill=255)
    clear = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    clear.paste(picture, (0, 0), shape)
    return clear.resize((size, size), Image.LANCZOS)


def strip(w, h):
    """The left side of the last page: the guitar hangs in the night, with lines of speed behind it."""
    k = 3
    picture = Image.new("RGBA", (w * k, h * k), NIGHT + (255,))
    draw = ImageDraw.Draw(picture)
    dice = random.Random(9)
    cx, cy, far = w * k / 2, h * k * 0.27, 1.2 * h * k
    for i in range(46):
        a = 2 * math.pi * (i + dice.uniform(-0.3, 0.3)) / 46
        near, thick = dice.uniform(0.30, 0.55) * h * k, dice.uniform(0.004, 0.013)
        draw.polygon([(cx + near * math.cos(a), cy + near * math.sin(a))] + [(cx + far * math.cos(a + s * thick), cy + far * math.sin(a + s * thick)) for s in (-1, 1)], fill=LINE)
    scale = 0.86 * w * k / W
    hung = guitar.resize((round(W * scale), round(H * scale)), Image.LANCZOS)
    at = ((w * k - hung.width) // 2, round(0.035 * h * k))
    picture.alpha_composite(hung.crop((0, 0, hung.width, min(hung.height, h * k - at[1]))), at)
    eyes(picture, at, scale)
    return picture.resize((w, h), Image.LANCZOS)


os.makedirs(OUT, exist_ok=True)
sizes = (16, 20, 24, 32, 40, 48, 64, 128, 256)
icons = [icon(s) for s in sizes]
icons[-1].save(os.path.join(OUT, "takatalvi.ico"), sizes=[(s, s) for s in sizes], append_images=icons[:-1])
icon(512).save(os.path.join(OUT, "takatalvi.png"), optimize=True)
for w, h in ((202, 386), (269, 515), (336, 643), (403, 772), (430, 824), (498, 953), (534, 1022)):
    strip(w, h).convert("RGB").save(os.path.join(OUT, f"wizard-{w}.png"), optimize=True)
for s in (58, 77, 97, 116, 124, 143, 159):
    corner = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    inner = round(0.8 * s)
    corner.alpha_composite(icon(inner), ((s - inner) // 2,) * 2)
    corner.save(os.path.join(OUT, f"corner-{s}.png"), optimize=True)
