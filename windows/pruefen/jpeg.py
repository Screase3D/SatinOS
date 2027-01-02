"""Prüft jpeg.cpp gegen Pillow: python3 pruefen/jpeg.py (in windows/, braucht g++, numpy, Pillow)"""
import math, pathlib, subprocess, sys, tempfile
import numpy as np
from PIL import Image, ImageDraw

T = pathlib.Path(tempfile.mkdtemp())
subprocess.run(["g++", "-O2", "-Wall", "-Wextra", "-Werror", "jpeg.cpp", "pruefen/jpeg.cpp", "-o", T / "jpeg"], check=True)

def motiv(w, h):
    y, x = np.mgrid[0:h, 0:w]
    b = Image.fromarray(np.stack([x * 255 // w, y * 255 // h, (np.sin(x / 40) * np.cos(y / 30) * 100 + 128)], -1).astype(np.uint8))
    d = ImageDraw.Draw(b)
    for i in range(0, h, 22): d.text((10 + i % 90, i), "Schrift, wie sie in Windows vorkommt 0123456789", fill=[(255, 255, 255), (0, 0, 0), (255, 60, 60)][i // 22 % 3])
    d.rectangle((w // 2, h // 3, w * 3 // 4, h // 2), fill=(255, 255, 255)); d.rectangle((w // 2, h // 2, w * 3 // 4, h * 2 // 3), fill=(0, 0, 0))
    return b

fehler = 0
rausch = Image.fromarray(np.random.default_rng(1).integers(0, 256, (600, 1024, 3), np.uint8))
for name, bild, g, voll, mind in [(n, b, g, v, m) for n, b in (("motiv", motiv(1024, 600)), ("krumm", motiv(333, 77))) for g, v, m in ((95, 1, 0), (88, 1, 0), (75, 0, 0), (40, 0, 0))] + [("rauschen", rausch, 100, 1, 30), ("weiss", Image.new("RGB", (1024, 600), "white"), 80, 0, 50), ("schwarz", Image.new("RGB", (1024, 600)), 80, 1, 50)]:
    a = np.asarray(bild); h, w = a.shape[:2]
    np.dstack([a[..., ::-1], np.zeros((h, w), np.uint8)]).tofile(T / "ein")
    r = subprocess.run([T / "jpeg", T / "ein", str(w), str(h), str(g), str(voll), T / "aus.jpg"], capture_output=True, text=True)
    j = Image.open(T / "aus.jpg"); j.draft("YCbCr", None); y = np.asarray(j).astype(np.float32)
    # So rechnet der Decoder im P4 zurück: Helligkeit 16 bis 235, Farbe 16 bis 240
    l, cb, cr = (y[..., 0] - 16) * 255 / 219, (y[..., 1] - 128) * 255 / 224, (y[..., 2] - 128) * 255 / 224
    d = np.clip(np.stack([l + 1.402 * cr, l - 0.344136 * cb - 0.714136 * cr, l + 1.772 * cb], -1), 0, 255)
    mse = float(((d - a) ** 2).mean()); db = 99 if mse < 1e-3 else 10 * math.log10(65025 / mse)
    if not mind: # so gut wie der übliche Encoder bei derselben Güte, etwas Verlust kostet der kleinere Bereich
        bild.save(T / "p.jpg", quality=g, subsampling=0 if voll else 2)
        mind = 10 * math.log10(65025 / float(((np.asarray(Image.open(T / "p.jpg")).astype(np.float32) - a) ** 2).mean())) - 1
    ok = not r.returncode and j.size == (w, h) and db > mind; fehler += not ok
    print("ok     " if ok else "FEHLER ", name, (w, h), "Güte", g, "volle Farbe" if voll else "halbe Farbe", f"{db:.1f} dB (mindestens {mind:.1f}), {(T / 'aus.jpg').stat().st_size // 1024} KB, {r.stdout.strip()} ms")
sys.exit(fehler > 0)
