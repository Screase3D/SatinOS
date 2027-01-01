"""Erzeugt Schriften, Icons und Hintergründe für components/ui/assets.

Aufruf:  python tools/assets/erzeugen.py <Ordner mit Sora.ttf und Figtree.ttf>
Quelle der Schriften: github.com/google/fonts, ofl/sora und ofl/figtree (variable Fassungen).
Die Ergebnisse sind eingecheckt, zum Bauen der Firmware braucht man dieses Skript nicht.
"""
import io
import json
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import freetype
import skia
import uharfbuzz as hb
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from PIL import Image, ImageEnhance, ImageFilter

REPO = Path(__file__).resolve().parents[2]
ZIEL = REPO / "components/ui/assets"
KOPF = "/* Erzeugt von tools/assets/erzeugen.py, nicht von Hand ändern. */\n"

TEXT = [c for c in range(0x20, 0x7F)] + [c for c in range(0xA0, 0x100) if c != 0xAD] + \
       [ord(c) for c in "–—‘’‚“”„•…€−"]
ZIFFERN = [ord(c) for c in "0123456789:–,.% "]
UHR = [ord(c) for c in "0123456789:–"]

# Name, Familie, Schnitt, Größe, Zeichen, Laufweite in px (LVGL selbst kann nur ganze Pixel)
SCHRIFTEN = [
    ("ui_sora_200_272", "Sora", 200, 272, UHR, 0),
    ("ui_sora_200_104", "Sora", 200, 104, ZIFFERN, 0),
    ("ui_sora_200_96", "Sora", 200, 96, ZIFFERN, 0),
    ("ui_sora_200_92", "Sora", 200, 92, ZIFFERN, 0),
    ("ui_sora_600_30", "Sora", 600, 30, TEXT, -0.5),
    ("ui_sora_600_24", "Sora", 600, 24, TEXT, -0.5),
    ("ui_sora_400_22", "Sora", 400, 22, TEXT, 0),
    ("ui_sora_400_20", "Sora", 400, 20, TEXT, 0),
    ("ui_figtree_700_20", "Figtree", 700, 20, TEXT, 0),
    ("ui_figtree_600_26", "Figtree", 600, 26, TEXT, 0),
    ("ui_figtree_600_22", "Figtree", 600, 22, TEXT, 0),
    ("ui_figtree_600_21", "Figtree", 600, 21, TEXT, 0),
    ("ui_figtree_600_20", "Figtree", 600, 20, TEXT, 0),
    ("ui_figtree_600_19", "Figtree", 600, 19, TEXT, 0),
    ("ui_figtree_600_18", "Figtree", 600, 18, TEXT, 0),
    ("ui_figtree_600_17", "Figtree", 600, 17, TEXT, 0),
    ("ui_figtree_400_20", "Figtree", 400, 20, TEXT, 0),
    ("ui_figtree_400_18", "Figtree", 400, 18, TEXT, 0),
    ("ui_figtree_400_17", "Figtree", 400, 17, TEXT, 0),
    ("ui_figtree_400_16", "Figtree", 400, 16, TEXT, 0),
]

# Nur im Prototyp vorhanden, nicht in icons.json
EIGENE = {
    "apps": "M6 6h.01M12 6h.01M18 6h.01M6 12h.01M12 12h.01M18 12h.01M6 18h.01M12 18h.01M18 18h.01",
    "pfeil": "M5 12h14M13 6l6 6-6 6",
    "wlan": "M3 9a14 14 0 0 1 18 0M6.5 13a9 9 0 0 1 11 0M10 17a4 4 0 0 1 4 0",
    "anzeige": "M12 8a4 4 0 1 0 .01 0M12 3v2M12 19v2M3 12h2M19 12h2M5.6 5.6 7 7M17 17l1.4 1.4M18.4 5.6 17 7M7 17l-1.4 1.4",
    "system": "M12 9a3 3 0 1 0 .01 0M12 3v3M12 18v3M3 12h3M18 12h3M5.6 5.6l2.2 2.2M16.2 16.2l2.2 2.2M18.4 5.6l-2.2 2.2M7.8 16.2l-2.2 2.2",
    "haken": "M5 12l4.5 4.5L19 7",
}
# Name, Größe in px, Strichstärke
ICONS = [(n, 24, 1.9) for n in ("home", "screen", "pad", "tools", "dash", "gear", "quick")] + [
    ("usb", 20, 2.0), ("bell", 22, 1.9), ("apps", 24, 3.4), ("cast", 24, 2.2), ("play", 24, 2.2), ("pfeil", 24, 2.2),
    ("wlan", 23, 1.9), ("anzeige", 23, 1.9), ("system", 23, 1.9), ("haken", 22, 2.4)]

HINTERGRUENDE = ["start"]

# Dithering wie in ui_hintergrund.c
BAYER = [[0]]
for _ in range(3):
    BAYER = [[4 * v for v in z] + [4 * v + 2 for v in z] for z in BAYER] + [[4 * v + 3 for v in z] + [4 * v + 1 for v in z] for z in BAYER]


def zahlen(werte, je_zeile=24):
    return ",\n".join(",".join(str(v) for v in werte[i:i + je_zeile]) for i in range(0, len(werte), je_zeile))


def schrift(name, datei, schnitt, groesse, zeichen, laufweite):
    font = TTFont(datei)
    instancer.instantiateVariableFont(font, {"wght": schnitt}, inplace=True)
    puffer = io.BytesIO()
    font.save(puffer)
    daten = puffer.getvalue()
    upem, hhea, cmap = font["head"].unitsPerEm, font["hhea"], font.getBestCmap()
    zeichen = sorted(c for c in set(zeichen) if c in cmap)
    assert len(zeichen) < 255

    ft = freetype.Face(io.BytesIO(daten))
    ft.set_pixel_sizes(0, groesse)
    bits, glyphen = [], ["{0}"]
    for c in zeichen:
        ft.load_char(chr(c), freetype.FT_LOAD_NO_HINTING | freetype.FT_LOAD_RENDER)
        b = ft.glyph.bitmap
        bild = b.buffer     # kopiert bei jedem Zugriff alles
        start = len(bits) // 2
        for y in range(b.rows):
            bits += [(bild[y * b.pitch + x] * 15 + 127) // 255 for x in range(b.width)]
        if len(bits) % 2:
            bits.append(0)
        vorschub = round(font["hmtx"][cmap[c]][0] * groesse * 16 / upem + laufweite * 16)
        glyphen.append("{.bitmap_index=%d,.adv_w=%d,.box_w=%d,.box_h=%d,.ofs_x=%d,.ofs_y=%d}" % (
            start, vorschub, b.width, b.rows, ft.glyph.bitmap_left, ft.glyph.bitmap_top - b.rows))
    daten8 = [bits[i] << 4 | bits[i + 1] for i in range(0, len(bits), 2)]

    hbfont = hb.Font(hb.Face(daten))
    def breite(text):
        buf = hb.Buffer()
        buf.add_str(text)
        buf.guess_segment_properties()
        hb.shape(hbfont, buf, {"kern": True, "liga": False, "calt": False})
        return sum(p.x_advance for p in buf.glyph_positions)
    einzeln = {c: breite(chr(c)) for c in zeichen}
    # Kerning nur für Grundzeichen und deutsche Umlaute, das hält die Tabelle klein
    eng = [c for c in zeichen if c < 0x7F or chr(c) in "ÄÖÜäöüß–"]
    paare = []
    for a in eng:
        for b_ in eng:
            k = breite(chr(a) + chr(b_)) - einzeln[a] - einzeln[b_]
            wert = k * groesse * 16 / upem
            if abs(wert) >= 2:
                paare.append((zeichen.index(a) + 1, zeichen.index(b_) + 1, wert))
    skala = max(16, int(max((abs(p[2]) for p in paare), default=0) * 16 / 127) + 1)

    auf, ab = hhea.ascent * groesse / upem, -hhea.descent * groesse / upem
    with open(ZIEL / f"{name}.c", "w", encoding="utf-8", newline="\n") as f:
        f.write(KOPF + f"/* {datei.stem} {schnitt}, {groesse} px. SIL Open Font License, siehe OFL-{datei.stem}.txt */\n")
        f.write('#include "lvgl.h"\n')
        f.write("static const uint8_t bits[] = {\n" + zahlen(daten8, 40) + "};\n")
        f.write("static const lv_font_fmt_txt_glyph_dsc_t glyphen[] = {\n" + ",\n".join(glyphen) + "};\n")
        f.write("static const uint16_t zeichen[] = {\n" + zahlen([c - zeichen[0] for c in zeichen]) + "};\n")
        f.write("static const lv_font_fmt_txt_cmap_t cmaps[] = {{.range_start=%d,.range_length=%d,.glyph_id_start=1,"
                ".unicode_list=zeichen,.list_length=%d,.type=LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}};\n"
                % (zeichen[0], zeichen[-1] - zeichen[0] + 1, len(zeichen)))
        if paare:
            f.write("static const uint8_t paare[] = {\n" + zahlen([v for p in paare for v in p[:2]], 40) + "};\n")
            f.write("static const int8_t werte[] = {\n" + zahlen([round(p[2] * 16 / skala) for p in paare], 40) + "};\n")
            f.write("static const lv_font_fmt_txt_kern_pair_t kern = {.glyph_ids=paare,.values=werte,.pair_cnt=%d,"
                    ".glyph_ids_size=0};\n" % len(paare))
        f.write("static const lv_font_fmt_txt_dsc_t dsc = {.glyph_bitmap=bits,.glyph_dsc=glyphen,.cmaps=cmaps,%s"
                ".kern_scale=%d,.cmap_num=1,.bpp=4,.bitmap_format=LV_FONT_FMT_TXT_PLAIN};\n"
                % (".kern_dsc=&kern," if paare else "", skala))
        f.write("const lv_font_t %s = {.get_glyph_dsc=lv_font_get_glyph_dsc_fmt_txt,"
                ".get_glyph_bitmap=lv_font_get_bitmap_fmt_txt,.line_height=%d,.base_line=%d,"
                ".subpx=LV_FONT_SUBPX_NONE,.underline_position=-2,.underline_thickness=1,.dsc=&dsc};\n"
                % (name, round(auf) + round(ab), round(ab)))
    print(f"{name}: {len(zeichen)} Zeichen, {len(paare)} Paare, {len(daten8) // 1024} KB")


def icons():
    pfade = json.loads((REPO / "design/icons.json").read_text(encoding="utf-8"))["icons"] | EIGENE
    c, h = [KOPF + '#include "ui_assets.h"\n'], []
    for name, px, strich in ICONS:
        flaeche = skia.Surface(px, px)
        with flaeche as leinwand:
            leinwand.clear(skia.ColorTRANSPARENT)
            svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{px}" height="{px}" viewBox="0 0 24 24" fill="none" '
                   f'stroke="#fff" stroke-width="{strich}" stroke-linecap="round" stroke-linejoin="round">'
                   f'<path d="{pfade[name]}"/></svg>')
            skia.SVGDOM.MakeFromStream(skia.MemoryStream(svg.encode())).render(leinwand)
        alpha = flaeche.makeImageSnapshot().toarray()[:, :, 3].flatten().tolist()
        c.append(f"static const uint8_t {name}_a8[] = {{\n{zahlen(alpha, px)}}};\n"
                 f"const lv_image_dsc_t ui_icon_{name} = {{.header={{.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_A8,"
                 f".w={px},.h={px},.stride={px}}},.data_size={px * px},.data={name}_a8}};\n")
        h.append(f"extern const lv_image_dsc_t ui_icon_{name};\n")
    (ZIEL / "ui_icons.c").write_text("".join(c), encoding="utf-8", newline="\n")
    return h


def hintergrund(name):
    """Scharf und weich (20 px, Sättigung 1,25 wie im Entwurf). 608 statt 600 Zeilen, weil der Decoder 16er-Blöcke will."""
    bild = Image.open(REPO / f"design/wallpapers/{name}.jpg").convert("RGB").resize((1024, 600), Image.LANCZOS)
    gross = Image.new("RGB", (1024 + 160, 600 + 160))   # Rand spiegeln, sonst dunkeln die Kanten ab
    gross.paste(bild.transpose(Image.FLIP_LEFT_RIGHT).crop((944, 0, 1024, 600)), (0, 80))
    gross.paste(bild.transpose(Image.FLIP_LEFT_RIGHT).crop((0, 0, 80, 600)), (1104, 80))
    gross.paste(bild, (80, 80))
    gross.paste(gross.crop((0, 80, 1184, 160)).transpose(Image.FLIP_TOP_BOTTOM), (0, 0))
    gross.paste(gross.crop((0, 600, 1184, 680)).transpose(Image.FLIP_TOP_BOTTOM), (0, 680))
    weich = ImageEnhance.Color(gross.filter(ImageFilter.GaussianBlur(20)).crop((80, 80, 1104, 680))).enhance(1.25)
    for endung, b in (("scharf", bild), ("weich", weich)):
        voll = Image.new("RGB", (1024, 608))
        voll.paste(b, (0, 0))
        voll.paste(b.crop((0, 599, 1024, 600)).resize((1024, 8)), (0, 600))
        datei = ZIEL / f"{name}_{endung}.jpg"
        # Der JPEG-Decoder des P4 erwartet Y von 16 bis 235 und Farbe von 16 bis 240. Übliche JPEGs nutzen 0 bis 255
        # und kämen zu dunkel heraus. Am PC sehen diese Dateien deshalb etwas flau aus.
        y, cb, cr = voll.convert("YCbCr").split()
        farbe = [round(128 + (v - 128) * 224 / 255) for v in range(256)]
        voll = Image.merge("YCbCr", (y.point([round(16 + v * 219 / 255) for v in range(256)]), cb.point(farbe), cr.point(farbe)))
        voll.save(datei, quality=92, subsampling=2, progressive=False)
        print(f"{datei.name}: {datei.stat().st_size // 1024} KB")


def vorschau():
    """Hintergrund "bild" als kleines Motiv in der Karte Bildschirm (250 x 194, mittig beschnitten)."""
    b = Image.open(REPO / "design/wallpapers/bild.jpg").convert("RGB")
    f = max(250 / b.width, 194 / b.height)
    g = (round(b.width * f), round(b.height * f))
    b = b.resize(g, Image.LANCZOS).crop((0, 0, 250, 194))
    leiste = Image.new("RGB", (250, 20), (10, 17, 24))   # Taskleiste, 72 % Deckkraft
    b.paste(Image.blend(b.crop((0, 174, 250, 194)), leiste, 0.72), (0, 174))
    px = []
    for i, (r, gr, bl) in enumerate(b.get_flattened_data()):
        d = BAYER[(i // 250) & 7][i % 250 & 7]
        px.append(min(255, r + (d >> 3)) >> 3 << 11 | min(255, gr + (d >> 4)) >> 2 << 5 | min(255, bl + (d >> 3)) >> 3)
    daten = [v for p in px for v in (p & 255, p >> 8)]
    (ZIEL / "ui_vorschau.c").write_text(
        KOPF + '#include "ui_assets.h"\nstatic const uint8_t daten[] __attribute__((aligned(4))) = {\n' + zahlen(daten, 40) +
        "};\nconst lv_image_dsc_t ui_vorschau_bild = {.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RGB565,"
        ".w=250,.h=194,.stride=500},.data_size=sizeof(daten),.data=daten};\n", encoding="utf-8", newline="\n")


def main():
    ordner = Path(sys.argv[1])
    with ProcessPoolExecutor() as pool:
        for lauf in [pool.submit(schrift, n, ordner / f"{f}.ttf", w, g, z, l) for n, f, w, g, z, l in SCHRIFTEN]:
            lauf.result()
    h = icons()
    for name in HINTERGRUENDE:
        hintergrund(name)
    vorschau()
    (ZIEL / "ui_assets.h").write_text(
        KOPF + '#pragma once\n#include "lvgl.h"\n\n' + "".join(f"extern const lv_font_t {s[0]};\n" for s in SCHRIFTEN) +
        "\n" + "".join(h) + "extern const lv_image_dsc_t ui_vorschau_bild;\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
