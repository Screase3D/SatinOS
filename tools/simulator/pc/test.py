"""Display-Seite gegen das echte Windows-Programm: test.py bau/pc SatinOS.exe. Braucht wine64, Xvfb, xdotool, ImageMagick, Pillow.

Klickt sich durch die Kopplung, vergleicht die Zahl auf beiden Seiten, lässt Bilder und Messwerte laufen, trennt, verbindet
neu und prüft das zuletzt angekommene Bild gegen den Bildschirm."""
import os, pathlib, re, shutil, subprocess, sys, tempfile, time
from PIL import Image, ImageChops, ImageStat

prog, exe = sys.argv[1], pathlib.Path(sys.argv[2])
SCHIRM = ":8"
arbeit = pathlib.Path(tempfile.mkdtemp()); shutil.copy(exe, arbeit / "SatinOS.exe")
umgebung = {"PATH": "/usr/bin:/bin", "HOME": os.environ["HOME"], "WINEPREFIX": str(arbeit / "wine"), "WINEDEBUG": "-all", "WINEDLLOVERRIDES": "mscoree=;mshtml=", "DISPLAY": SCHIRM}
fehler = 0

def pruefe(was, ok, mehr=""):
    global fehler
    fehler += not ok
    print("ok     " if ok else "FEHLER ", was, mehr, flush=True)

def x(*a): return subprocess.run(a, env=umgebung, capture_output=True, text=True).stdout.strip()
def foto(datei): subprocess.run(f"import -silent -window root {datei}", shell=True, env=umgebung, check=True)

pathlib.Path("aus").mkdir(exist_ok=True)
pathlib.Path("aus/pc_partner.bin").unlink(missing_ok=True)
xvfb = subprocess.Popen(["Xvfb", SCHIRM, "-screen", "0", "1920x1080x24"], stderr=subprocess.DEVNULL)
geraet = subprocess.Popen([prog], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=open("aus/pc.log", "w"), text=True, bufsize=1)
time.sleep(1)
def g(befehl):
    geraet.stdin.write(befehl + "\n")
    return geraet.stdout.readline().strip()
def stand(): return dict(re.findall(r"(\w+)=(.*?)(?= \w+=|$)", g("stand")))
def warte(was, bis, s=15):
    ende = time.time() + s
    while time.time() < ende:
        if bis(stand()): return pruefe(was, True, f"nach {s - ende + time.time():.1f} s")
        time.sleep(0.1)
    pruefe(was, False, str(stand())); raise SystemExit(1)

try:
    subprocess.run(["/usr/lib/wine/wine64", "wineboot", "-i"], env=umgebung, stderr=subprocess.DEVNULL, timeout=120)
    subprocess.run(["xsetroot", "-solid", "#205080"], env=umgebung) if shutil.which("xsetroot") else None
    def start(*a): return subprocess.Popen(["/usr/lib/wine/wine64", str(arbeit / "SatinOS.exe"), *a], env=umgebung, stderr=subprocess.DEVNULL)
    def beenden(p): # nur unser eigenes Programm
        p.terminate(); p.wait()
    pc = start(); time.sleep(4)
    fenster = x("xdotool", "search", "--name", "^SatinOS$").split()
    pruefe("Fenster da", bool(fenster))
    f = fenster[-1]
    def klick(px, py):
        x("xdotool", "mousemove", "--window", f, str(px), str(py)); time.sleep(0.15); x("xdotool", "click", "1"); time.sleep(0.4)
    def fensterbild(name): subprocess.run(f"import -silent -window {f} aus/{name}.png", shell=True, env=umgebung)
    fensterbild("pc_start")
    Y = int(os.environ.get("KARTE_Y", "104"))  # oberer Rand der Karte WLAN
    klick(760, Y + 29); fensterbild("pc_wlan")
    klick(546, Y + 102); x("xdotool", "type", "127.0.0.1"); time.sleep(0.3)
    klick(616, Y + 162)
    warte("Display fragt", lambda s: s["zahl"])
    fensterbild("pc_zahl"); zahl = stand()["zahl"]; print("        Zahl am Display:", zahl, "von", stand()["zahl_name"])
    pruefe("noch nicht verbunden", stand()["verbunden"] == "0")
    klick(516, Y + 162); fensterbild("pc_bestaetigt")
    pruefe("am PC allein reicht nicht", stand()["verbunden"] == "0")
    g("erlauben 1")
    warte("verbunden", lambda s: s["verbunden"] == "1"); time.sleep(3)
    print("       ", g("stand")); w = g("werte"); print("       ", w); pruefe("Messwerte", "cpu=" in w and "ram=0 " not in w)
    for lage in range(3):
        g(f"bild 1 0 {lage} 30"); time.sleep(3); foto("aus/pc_soll.png")
        b = Image.open("aus/pc.jpg").convert("YCbCr"); soll = Image.open("aus/pc_soll.png").convert("RGB")
        y = b.split()[0].point(lambda v: min(255, max(0, round((v - 16) * 255 / 219))))
        k = [min, max][lage] (1024 / soll.width, 600 / soll.height) if lage < 2 else 0
        w, h = (round(soll.width * k), round(soll.height * k)) if k else (1024, 600)
        ganz = Image.new("RGB", (1024, 600)); ganz.paste(soll.resize((w, h), Image.BOX), ((1024 - w) // 2, (600 - h) // 2))
        d = ImageStat.Stat(ImageChops.difference(ganz.convert("L"), y)).mean[0]
        pruefe(f"Bild stimmt, Lage {lage}", b.size == (1024, 600) and d < 4, f"Abweichung {d:.2f}")
    fensterbild("pc_sendet")
    # Bewegung, damit Bilder fließen
    ende = time.time() + 5; i = 0; spitze = 0
    while time.time() < ende:
        i += 1; x("xdotool", "mousemove", str(300 + i * 13 % 900), str(200 + i * 7 % 600)); spitze = max(spitze, int(stand()["bilder"]))
    pruefe("flüssig bei Bewegung", spitze >= 15, f"{spitze} Bilder/s")
    # Steuern: erst verboten, dann erlaubt. 1920 x 1080 eingepasst ist 1024 x 576 mit 12 Zeilen Rand oben.
    def maus(): return tuple(int(v) for v in re.findall(r"[xy]:(\d+)", x("xdotool", "getmouselocation")))
    def nah(a, b): return abs(a[0] - b[0]) <= 2 and abs(a[1] - b[1]) <= 2
    def finger(art, px, py): g(f"finger {art} {px} {py} 1"); time.sleep(0.25)
    def setzen(px, py): x("xdotool", "mousemove", str(px), str(py)); time.sleep(0.4)
    g("bild 1 0 0 30"); time.sleep(0.5); setzen(900, 700); finger(1, 100, 100); finger(0, 100, 100)
    pruefe("ohne Erlaubnis passiert nichts", stand()["steuern"] == "0" and nah(maus(), (900, 700)), str(maus()))
    klick(360, Y + 135); warte("am PC erlaubt", lambda s: s["steuern"] == "1", 5); fensterbild("pc_erlaubt"); time.sleep(0.5)
    setzen(900, 700); finger(1, 512, 300); a = maus(); finger(2, 812, 400); b = maus(); finger(0, 812, 400)
    pruefe("Finger trifft und zieht", nah(a, (961, 541)) and nah(b, (1523, 728)), f"{a} {b}")
    setzen(900, 700); finger(1, 400, 4); finger(2, 400, 300); finger(0, 400, 300); pruefe("schwarzer Rand zählt nicht", nah(maus(), (900, 700)), str(maus()))
    setzen(960, 540); g("bild 1 0 3 30"); time.sleep(1.5)
    def eins(was, l, o):
        foto("aus/pc_soll.png"); y = Image.open("aus/pc.jpg").convert("YCbCr").split()[0].point(lambda v: min(255, max(0, round((v - 16) * 255 / 219))))
        d = ImageStat.Stat(ImageChops.difference(Image.open("aus/pc_soll.png").convert("L").crop((l, o, l + 1024, o + 600)), y)).mean[0]; pruefe(was, d < 2, f"Abweichung {d:.2f}")
    eins("1:1, Mitte", 448, 240); setzen(1900, 1000); time.sleep(1); eins("1:1 folgt dem Zeiger", 896, 480)
    finger(1, 30, 40); a = maus(); time.sleep(0.5); eins("steht, solange der Finger liegt", 896, 480); finger(0, 30, 40); pruefe("1:1 trifft", nah(a, (926, 520)), str(a))
    klick(360, Y + 135); warte("wieder verboten", lambda s: s["steuern"] == "0", 5)
    # Ändert sich nur ab und zu etwas Kleines, darf nicht das ganze Bild zwischen unscharf und scharf pulsieren
    def guete():
        for _ in range(5):
            try: b = Image.open("aus/pc.jpg"); return b.quantization[0][0], b.layer[0][1:3]
            except (OSError, SyntaxError): time.sleep(0.01) # wird gerade geschrieben
    g("bild 1 0 0 30"); setzen(600, 500); time.sleep(2.5); arten = {}; ende = time.time() + 6; n = 0
    while time.time() < ende:
        if int((ende - time.time()) * 10) % 10 < 2: n += 1; x("xdotool", "mousemove", str(600 + n % 40), "500") # 0,2 s lang, einmal je Sekunde
        a = guete(); arten[a] = arten.get(a, 0) + 1; time.sleep(0.02)
    pruefe("Kleinigkeiten lassen das Bild scharf", len(arten) == 1, str(arten))
    frei = 0
    for i in range(12):
        g("bild 1 0 0 30"); time.sleep(0.3 + i % 4 * 0.11); x("xdotool", "mousemove", str(300 + i * 40), "300")
        g(f"bild 0 {i % 2 * 99} 0 30"); time.sleep(0.5); s = stand(); frei += s["decoder"] == "0" and s["verbunden"] == "1"
    pruefe("Bild aus gibt den Speicher frei", frei == 12, f"{frei} von 12 Mal")
    g("wlan 0"); warte("WLAN aus trennt", lambda s: s["verbunden"] == "0", 5)
    g("wlan 1"); warte("verbindet von selbst neu", lambda s: s["verbunden"] == "1", 20)
    beenden(pc); warte("PC beendet", lambda s: s["verbunden"] == "0", 8)
    pc = start("--leise"); warte("Neustart verbindet ohne Zahl", lambda s: s["verbunden"] == "1", 20)
    g("vergessen"); warte("Vergessen trennt", lambda s: s["verbunden"] == "0", 5); time.sleep(6)
    pruefe("und lässt niemanden mehr hinein", stand()["verbunden"] == "0")
    beenden(pc)
finally:
    geraet.terminate()
    subprocess.run(["/usr/bin/wineserver-stable", "-k"], env=umgebung) if pathlib.Path("/usr/bin/wineserver-stable").exists() else None
    xvfb.terminate()
print(fehler, "Fehler"); sys.exit(fehler > 0)
