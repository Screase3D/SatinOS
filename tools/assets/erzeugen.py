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
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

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

# Feste Breite für das Terminal: Zeichen genau 10 px breit, mit Rahmen- und Blockzeichen
MONO = TEXT + [c for c in range(0x2500, 0x2580)] + [c for c in range(0x2580, 0x25A0)] + \
       [ord(c) for c in "←↑→↓√×❯⚠●○■□▪▶◀▲▼◆…•λπ│⋮"]
MONO_BREITE = 10
SCHRIFTEN.append(("ui_mono_16", "JetBrainsMono", 400, 16, MONO, 0))

# Nur im Prototyp vorhanden, nicht in icons.json
EIGENE = {
    "apps": "M6 6h.01M12 6h.01M18 6h.01M6 12h.01M12 12h.01M18 12h.01M6 18h.01M12 18h.01M18 18h.01",
    "pfeil": "M5 12h14M13 6l6 6-6 6",
    "wlan": "M3 9a14 14 0 0 1 18 0M6.5 13a9 9 0 0 1 11 0M11.6 17.6a.4 .4 0 1 0 .8 0a.4 .4 0 1 0-.8 0",
    "sonne": "M12 8a4 4 0 1 0 .01 0M12 3v2M12 19v2M3 12h2M19 12h2M5.6 5.6 7 7M17 17l1.4 1.4M18.4 5.6 17 7M7 17l-1.4 1.4",
    "mond": "M20 14.5A8.5 8.5 0 0 1 9.500 4a8.500 8.500 0 1 0 10.500 10.500z",
    "haken": "M5 12l4.5 4.5L19 7",
    "minus": "M5 12h14",
    "links": "M14.5 5.5 8 12l6.5 6.5",
    "rechts": "M9.5 5.5 16 12l-6.5 6.5",
    "hoch": "M12 19V5M6 11l6-6 6 6",
    "ton": "M4 9.500v5h3.500L12 18.500v-13L7.500 9.500zM15.500 9a4.200 4.200 0 0 1 0 6M18 6.500a7.800 7.800 0 0 1 0 11",
    "stumm": "M4 9.500v5h3.500L12 18.500v-13L7.500 9.500zM15.500 9.500l5 5M20.500 9.500l-5 5",
    "stift": "M4 20l1-4.500L16 4.500l3.500 3.500-11 11zM14 6.500l3.500 3.500",
    "muell": "M4 7h16M9.500 7V4h5v3M6 7l1 13.500h10L18 7M10 11v6M14 11v6",
    "schloss": "M5.500 11h13v9.500h-13zM8 11V8a4 4 0 0 1 8 0v3M12 15v2",
    "design": "M12 3.500s-6 6.300-6 10.500a6 6 0 0 0 12 0c0-4.200-6-10.500-6-10.500zM9 14.500a3 3 0 0 0 3 3",
    "neu": "M19.500 12a7.500 7.500 0 1 1-2.200-5.300L19.500 9M19.500 4.500V9H15",
    "zufall": "M3.500 7H7l9.500 10h4M3.500 17H7l2.500-2.700M13.500 9.700 16.500 7h4M18 4.500 20.500 7 18 9.500M18 14.500l2.500 2.500-2.500 2.500",
    "stopp": "M6.500 6.500h11v11h-11z",
    "fahne": "M6 21V4h11l-2 4 2 4H6",
    "welt": "M12 3.500a8.500 8.500 0 1 0 .01 0M3.500 12h17M12 3.500c-5 5-5 12 0 17M12 3.500c5 5 5 12 0 17",
    "lupe": "M10.500 4a6.500 6.500 0 1 0 .01 0M15.500 15.500 20.500 20.500",
    "wecker": "M12 6.500a7 7 0 1 0 .01 0M12 10v3.500l2.500 1.500M4 6.500l3-2.500M20 6.500 17 4",
    "sanduhr": "M6.500 3.500h11M6.500 20.500h11M7.500 3.500c0 5 3.500 6 4.500 8.500 1-2.500 4.500-3.500 4.500-8.500M7.500 20.500c0-5 3.500-6 4.500-8.500 1 2.500 4.500 3.500 4.500 8.500",
    "punkt": "M12 11.500h.01M12 12h.01",
    "terminal": "M3.500 5h17v14h-17zM7 9.500l3 2.500-3 2.500M12.500 14.500h4.500",
    "tools": "M3.500 8.500h17V19h-17zM8.500 8.500V5h7v3.500M3.500 13H10M14 13h6.500M10 11.500h4v3.500h-4z",
    "pins": "M5 4h14v16H5zM9.500 8h.01M14.500 8h.01M9.500 12h.01M14.500 12h.01M9.500 16h.01M14.500 16h.01",
    "test": "M3 12.500h4l2.500-7 4.500 13 2.500-6H21",
    "qr": "M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h2.500v2.500H14zM20 14v6h-3",
    "runter": "M12 5v14M6 13l6 6 6-6",
    "tausch": "M4 8.500h15M15.500 5l3.500 3.500-3.500 3.500M20 15.500H5M8.500 12 5 15.500 8.500 19",
    "pult": "M4 4h7v7H4zM13 4h7v7h-7zM4 13h7v7H4zM13 13h7v7h-7z",
}
# Name, Größe in px, Strichstärke. Mit g am Ende die große Fassung für die App-Symbole.
ICONS = [(n, 24, 1.9) for n in ("home", "tools", "gear", "quick", "timer", "chip", "bell", "cal", "todo", "note", "calc", "music",
                                "mic", "file", "sd", "power", "photo", "net", "remote", "book", "speed", "sonne", "mond", "ton", "stumm",
                                "stift", "muell", "schloss", "design", "neu", "zufall", "stopp", "fahne", "welt", "lupe",
                                "wecker", "sanduhr", "wlan", "links", "rechts", "hoch", "runter", "minus", "plus", "nxt", "prv",
                                "terminal", "serial", "keys", "pins", "test", "qr", "tausch", "pc")] + [
    ("apps", 24, 3.4), ("play", 24, 2.2), ("pause", 24, 2.6), ("x", 22, 2.2), ("haken", 22, 2.4)] + [
    (n + "_g", 38, 1.7) for n in ("gear", "bell", "timer", "tools", "cal", "todo", "note", "calc", "music", "mic", "stopp", "file", "neu",
                                      "terminal", "serial", "pins", "test", "qr", "chip", "net", "wlan", "lupe", "welt", "photo", "tausch", "pc")]

HINTERGRUENDE = ["start", "bild", "gaming", "tools"]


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
    mono = name.startswith("ui_mono")
    assert mono or len(zeichen) < 255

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
        vorschub = MONO_BREITE * 16 if mono else round(font["hmtx"][cmap[c]][0] * groesse * 16 / upem + laufweite * 16)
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
    eng = [] if mono else [c for c in zeichen if c < 0x7F or chr(c) in "ÄÖÜäöüß–"]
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
                   f'<path d="{pfade[name.removesuffix('_g')]}"/></svg>')
            skia.SVGDOM.MakeFromStream(skia.MemoryStream(svg.encode())).render(leinwand)
        alpha = flaeche.makeImageSnapshot().toarray()[:, :, 3].flatten().tolist()
        c.append(f"static const uint8_t {name}_a8[] = {{\n{zahlen(alpha, px)}}};\n"
                 f"const lv_image_dsc_t ui_icon_{name} = {{.header={{.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_A8,"
                 f".w={px},.h={px},.stride={px}}},.data_size={px * px},.data={name}_a8}};\n")
        h.append(f"extern const lv_image_dsc_t ui_icon_{name};\n")
    # Leuchten um den aktiven Knopf der Leiste (52 px, Radius 18, Weite 26). Als Bild kostet es beim Zeichnen fast nichts.
    l = Image.new("L", (104, 104))
    ImageDraw.Draw(l).rounded_rectangle((26, 26, 77, 77), 18, fill=136)
    l = l.filter(ImageFilter.GaussianBlur(12))
    c.append(f"static const uint8_t leuchten_a8[] = {{\n{zahlen(list(l.tobytes()), 104)}}};\n"
             "const lv_image_dsc_t ui_icon_leuchten = {.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_A8,"
             ".w=104,.h=104,.stride=104},.data_size=10816,.data=leuchten_a8};\n")
    h.append("extern const lv_image_dsc_t ui_icon_leuchten;\n")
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
    """Kleine Bilder der Hintergründe für die Auswahl in den Einstellungen"""
    w, h, c = 168, 98, [KOPF + '#include "ui_assets.h"\n']
    for name in HINTERGRUENDE:
        b = Image.open(REPO / f"design/wallpapers/{name}.jpg").convert("RGB").resize((w, h), Image.LANCZOS)
        px = [r >> 3 << 11 | g >> 2 << 5 | bl >> 3 for r, g, bl in b.get_flattened_data()]
        c.append(f"static const uint8_t {name}[] __attribute__((aligned(4))) = {{\n"
                 + zahlen([v for p in px for v in (p & 255, p >> 8)], 40) + "};\n")
    c.append(f"const lv_image_dsc_t ui_vorschau[{len(HINTERGRUENDE)}] = {{\n" + "".join(
        "    {.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RGB565,"
        f".w={w},.h={h},.stride={w * 2}}},.data_size=sizeof({n}),.data={n}}},\n" for n in HINTERGRUENDE) + "};\n")
    (ZIEL / "ui_vorschau.c").write_text("".join(c), encoding="utf-8", newline="\n")
    return f"extern const lv_image_dsc_t ui_vorschau[{len(HINTERGRUENDE)}];\n"


def main():
    ordner = Path(sys.argv[1])
    with ProcessPoolExecutor() as pool:
        for lauf in [pool.submit(schrift, n, ordner / f"{f}.ttf", w, g, z, l) for n, f, w, g, z, l in SCHRIFTEN]:
            lauf.result()
    h = icons()
    for name in HINTERGRUENDE:
        hintergrund(name)
    h.append(vorschau())
    (ZIEL / "ui_assets.h").write_text(
        KOPF + '#pragma once\n#include "lvgl.h"\n\n' + "".join(f"extern const lv_font_t {s[0]};\n" for s in SCHRIFTEN) +
        "\n" + "".join(h) , encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
