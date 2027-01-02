"""Erzeugt Testbilder mit Pillow, liest sie mit sys_bild.c und vergleicht mit Pillow. Aufruf aus diesem Ordner."""
import io, math, subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageOps

A = Path("../bau/bilder"); A.mkdir(parents=True, exist_ok=True)
fehler = 0

def motiv(w, h):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    r = 128 + 100 * np.sin(x / w * 9) * np.cos(y / h * 5); g = 255 * x / w; b = 255 * y / h
    i = Image.fromarray(np.stack([r, g, b], -1).clip(0, 255).astype(np.uint8))
    d = ImageDraw.Draw(i)
    for k in range(12):
        d.ellipse((w * k / 12, h * k / 14, w * k / 12 + w / 6, h * k / 14 + h / 5), fill=(k * 21, 255 - k * 20, 90 + k * 9), outline="white", width=3)
    d.text((w / 10, h * .7), "SatinOS Foto", fill="white", font_size=h / 8)
    return i

def exif(lage, vorschau=None):
    e = Image.Exif(); e[0x0112] = lage
    b = e.tobytes()
    if vorschau is None: return b
    # IFD1 mit dem kleinen Bild von Hand, Pillow schreibt keins
    k = io.BytesIO(); vorschau.save(k, "JPEG", quality=80); k = k.getvalue()
    t = b"II*\0" + (8).to_bytes(4, "little")
    def e_(tag, art, n, v): return tag.to_bytes(2, "little") + art.to_bytes(2, "little") + n.to_bytes(4, "little") + v.to_bytes(4, "little")
    i1 = 8 + 2 + 12 + 4; anfang = i1 + 2 + 24 + 4
    t += (1).to_bytes(2, "little") + e_(0x112, 3, 1, lage) + i1.to_bytes(4, "little")
    t += (2).to_bytes(2, "little") + e_(0x201, 4, 1, anfang) + e_(0x202, 4, 1, len(k)) + bytes(4) + k
    return b"Exif\0\0" + t

def flaeche(b, w, h):
    """Genaues Flächenmittel, Pillows BOX zählt Punkte am Rand ganz oder gar nicht"""
    a = np.asarray(b).astype(np.float64)
    for n in (h, w):
        g = np.linspace(0, a.shape[0], n + 1); s = np.concatenate([np.zeros((1, *a.shape[1:])), a.cumsum(0)]); i = g.astype(int).clip(0, a.shape[0] - 1)
        k = s[i] + (g - i)[:, None, None] * a[i]
        a = ((k[1:] - k[:-1]) / (a.shape[0] / n)).swapaxes(0, 1)
    return a.astype(np.float32)

faelle = []   # Datei, Wunsch, Vergleichsbild, mindestens dB
def fall(name, bild, w, h, fuellen=0, mind=30, rgb=1, vorschau=0): faelle.append((name, bild, w, h, fuellen, mind, rgb, vorschau))

m = motiv(1203, 805)
for sub in (0, 1, 2):
    for prog in (0, 1):
        n = A / f"s{sub}p{prog}.jpg"; m.save(n, quality=92, subsampling=sub, progressive=bool(prog))
        ref = Image.open(n).convert("RGB")
        for w, h in ((1203, 805), (1024, 600), (601, 400), (300, 200), (150, 100), (97, 61)): fall(n, ref, w, h, mind=32 if w > 400 else 29)
        fall(n, ref, 240, 240, 1)
m.save(A / "neustart.jpg", quality=85, restart_marker_blocks=7); fall(A / "neustart.jpg", Image.open(A / "neustart.jpg"), 640, 480)
m.save(A / "neustartp.jpg", quality=85, restart_marker_rows=1, progressive=True); fall(A / "neustartp.jpg", Image.open(A / "neustartp.jpg"), 640, 480)
m.convert("L").save(A / "grau.jpg"); fall(A / "grau.jpg", m.convert("L").convert("RGB"), 500, 500)
m.convert("L").save(A / "graup.jpg", progressive=True); fall(A / "graup.jpg", m.convert("L").convert("RGB"), 500, 500)
m.save(A / "rgb.jpg", quality=92, keep_rgb=True); fall(A / "rgb.jpg", m, 500, 500)
m.convert("CMYK").save(A / "cmyk.jpg", quality=92); fall(A / "cmyk.jpg", Image.open(A / "cmyk.jpg").convert("RGB"), 500, 500, mind=28)
for l in range(1, 9):
    n = A / f"lage{l}.jpg"; m.save(n, quality=92, exif=exif(l, motiv(160, 107))); ref = ImageOps.exif_transpose(Image.open(n))
    fall(n, ref, 400, 300); fall(n, ref, 200, 130, 1)
    fall(n, ref, 160, 160, mind=14, vorschau=1)
for g in ((1, 1), (7, 9), (8, 8), (17, 3)):
    k = motiv(160, 90).resize(g); n = A / f"klein{g[0]}.jpg"; k.save(n, quality=95, subsampling=2); fall(n, Image.open(n).convert("RGB"), 1024, 600, mind=24)
    k.save(A / f"klein{g[0]}.png"); fall(A / f"klein{g[0]}.png", k, 1024, 600, mind=60)
gr = motiv(4032, 3024); gr.save(A / "handy.jpg", quality=90); fall(A / "handy.jpg", gr, 1024, 600); fall(A / "handy.jpg", gr, 168, 168, 1, 29); fall(A / "handy.jpg", gr, 2000, 1500)
gr.save(A / "handyp.jpg", quality=90, progressive=True); fall(A / "handyp.jpg", gr, 1024, 600)
grund = Image.new("RGB", m.size, (20, 24, 29))
fall(A / "p.png", m, 1024, 600, mind=45); m.save(A / "p.png")
fall(A / "p.png", m, 300, 300, 1, mind=45)
m.convert("L").save(A / "l.png"); fall(A / "l.png", m.convert("L").convert("RGB"), 500, 500, mind=45)
q = m.quantize(200); q.save(A / "palette.png"); fall(A / "palette.png", q.convert("RGB"), 500, 500, mind=45)
q = m.quantize(13); q.save(A / "palette4.png", bits=4); fall(A / "palette4.png", q.convert("RGB"), 500, 500, mind=45)
m.convert("1").save(A / "eins.png"); fall(A / "eins.png", m.convert("1").convert("RGB"), 1203, 805, mind=60)
al = m.copy(); al.putalpha(Image.linear_gradient("L").resize(m.size)); al.save(A / "rgba.png"); fall(A / "rgba.png", Image.composite(m, grund, al.getchannel("A")), 500, 500, mind=42)
al.convert("LA").save(A / "la.png"); fall(A / "la.png", Image.composite(m.convert("L").convert("RGB"), grund, al.getchannel("A")), 500, 500, mind=42)
Image.fromarray((np.asarray(m.convert("L")).astype(np.uint16) * 257)).save(A / "l16.png"); fall(A / "l16.png", m.convert("L").convert("RGB"), 500, 500, mind=45)
rausch = Image.fromarray(np.random.default_rng(1).integers(0, 255, (500, 700, 3), np.uint8)); rausch.save(A / "rausch.png"); fall(A / "rausch.png", rausch, 700, 500, mind=60)
m.save(A / "b.bmp"); fall(A / "b.bmp", m, 1203, 805, mind=60); fall(A / "b.bmp", m, 300, 200, 1, mind=45)
q = m.quantize(200); q.save(A / "b8.bmp"); fall(A / "b8.bmp", q.convert("RGB"), 500, 400, mind=45)
al.save(A / "b32.bmp"); fall(A / "b32.bmp", m, 500, 400, mind=45)
fall(A / "s0p0.jpg", Image.open(A / "s0p0.jpg"), 1024, 600, rgb=0, mind=30)

ein = "".join(f"{n} {w} {h} {f} {r} {v} {A}/aus{i}\n" for i, (n, _, w, h, f, _, r, v) in enumerate(faelle))
aus = subprocess.run(["../bau/bild", "laden"], input=ein, text=True, capture_output=True)
if aus.returncode: sys.exit(aus.stderr[-3000:])
zeilen = aus.stdout.split("\n")
schlecht = 99
for i, (n, ref, w, h, f, mind, rgb, v) in enumerate(faelle):
    e, bw, bh, ew, eh, ms = zeilen[i].split(); e, bw, bh, ew, eh = map(int, (e, bw, bh, ew, eh))
    ref = ref.convert("RGB"); k = (max if f else min)(w / ref.width, h / ref.height); k = min(k, 1)
    if e: print("FEHLER ", n.name, w, h, "Code", e); fehler += 1; continue
    d = np.fromfile(A / f"aus{i}", np.uint8 if rgb else np.uint16)
    if rgb: d = d.reshape(bh, bw, 3)
    else: d = d.reshape(bh, bw); d = np.stack([(d >> 11) * 255 // 31, (d >> 5 & 63) * 255 // 63, (d & 31) * 255 // 31], -1)
    gw, gh = ref.width * k, ref.height * k
    if v: gut = bw <= w and bh <= h
    else: gut = (ew, eh) == ref.size and abs(bw - min(w, gw)) <= 1 and abs(bh - min(h, gh)) <= 1
    voll = flaeche(ref, *((bw, bh) if v else (max(1, int(gw + .5)), max(1, int(gh + .5)))))
    l, o = (voll.shape[1] - bw) // 2, (voll.shape[0] - bh) // 2
    r = voll[o:o + bh, l:l + bw]
    mse = float(((r - d) ** 2).mean()); db = 99 if mse < 1e-9 else 10 * math.log10(65025 / mse)
    ok = gut and db >= mind
    if "-v" in sys.argv or not ok or "handy" in n.name: print("ok     " if ok else "FEHLER ", n.name, f"{bw}x{bh}", f"{db:.1f} dB", ms, "ms")
    fehler += not ok
print(len(faelle), "Bilder gelesen,", fehler, "Fehler")

for g, mind in ((95, 38), (60, 30)):
    for groesse in ((1024, 600), (333, 77)):
        b = motiv(*groesse); np.asarray(b).tofile(A / "roh")
        r = subprocess.run(["../bau/bild", "schreiben", A / "roh", str(groesse[0]), str(groesse[1]), str(g), A / "neu.jpg"]).returncode
        z = np.asarray(Image.open(A / "neu.jpg").convert("RGB")).astype(np.float32)
        db = 10 * math.log10(65025 / float(((z - np.asarray(b)) ** 2).mean())); ok = not r and db > mind
        print("ok     " if ok else "FEHLER ", "geschrieben", groesse, g, f"{db:.1f} dB, {(A / 'neu.jpg').stat().st_size // 1024} KB"); fehler += not ok
import shutil
K = A / "karte"; shutil.rmtree(K, ignore_errors=True); K.mkdir(); shutil.copy(A / "handy.jpg", K)
z = [l.split() for l in subprocess.run(["../bau/bild", "vorrat", K, K / "handy.jpg", A / "vorrat"], capture_output=True, text=True).stdout.split("\n") if l]
ok = len(z) == 4 and all(l[:4] == ["800", "600", "4032", "3024"] for l in z)
if ok:
    b = [np.fromfile(A / f"vorrat{i}", np.uint16).reshape(600, 800) for i in range(4)]
    b = [np.stack([(d >> 11) * 255 // 31, (d >> 5 & 63) * 255 // 63, (d & 31) * 255 // 31], -1) for d in b]
    soll = flaeche(gr, 800, 600); db = [10 * math.log10(65025 / float(((soll - d) ** 2).mean())) for d in b]
    zeiten = [float(l[4]) for l in z]
    ok = min(db) > 29 and zeiten[1] < zeiten[0] / 3 and zeiten[2] > zeiten[1] * 2 and zeiten[3] > zeiten[1] * 2
    print("ok     " if ok else "FEHLER ", "Vorrat: erst, dann, abgeschnitten, geändert", [f"{d:.1f} dB {t} ms" for d, t in zip(db, zeiten)], len(list((K / "SatinOS/.vorschau").iterdir())), "Dateien")
else: print("FEHLER  Vorrat", z)
fehler += not ok
k = [str(A / n) for n in ("s2p0.jpg", "s2p1.jpg", "neustart.jpg", "lage6.jpg", "cmyk.jpg", "p.png", "palette4.png", "rgba.png", "b8.bmp")]
r = subprocess.run(["../bau/bild", "kaputt", *k], capture_output=True, text=True); print(r.stdout.strip() or r.stderr[-2500:]); fehler += r.returncode != 0
print(fehler, "Fehler"); sys.exit(fehler > 0)
