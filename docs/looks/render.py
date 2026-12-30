"""SVG to PNG with a headless Chrome."""
import os, pathlib, subprocess, tempfile

CHROME = os.environ.get("CHROME", "google-chrome")


def png(svg, out, width, height, scale=1):
    page = f'<!doctype html><style>html,body{{margin:0;background:#05080f}}svg{{display:block}}</style>{svg}'
    with tempfile.TemporaryDirectory() as d:
        f = pathlib.Path(d) / "page.html"
        f.write_text(page, encoding="utf-8")
        subprocess.run([CHROME, "--headless=new", "--no-sandbox", "--disable-gpu", "--hide-scrollbars",
                        f"--force-device-scale-factor={scale}", f"--user-data-dir={d}/p",
                        f"--window-size={int(width)},{int(height)}", f"--screenshot={out}", f"file://{f}"],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=300)
    return out
