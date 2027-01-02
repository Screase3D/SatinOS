/* App "PC": Messwerte eines verbundenen Windows-PCs und sein Bildschirm als Vollbild */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys_bild.h"
#include "sys_pc.h"
#include "sys_werte.h"
#include "ui_intern.h"

static sys_pc_stand_t s_st;
static bool s_voll; /* der Bildschirm des PCs ist zu sehen */

static void wuenschen(bool bild)
{
    sys_pc_wuenschen(&(sys_pc_wunsch_t){ .bild = bild, .monitor = sys_wert("pc_monitor", 0), .lage = LV_CLAMP(0, sys_wert("pc_lage", 0), 2), .bilder = sys_wert("pc_bilder", 30) });
}

static void weg(lv_event_t *e)
{
    const ui_bereich_t o = ui_offen();
    if (o == UI_PC && s_voll) return; /* nur neu gezeichnet */
    wuenschen(false);
    sys_pc_bild_weg();
    if (o != UI_RUHEMODUS && o != UI_SPERRE) s_voll = false; /* nach dem Schlafen geht es mit dem Bild weiter */
}

/* ---- Zahlen ---- */

static void zahl(char *z, size_t n, float w, int stellen, const char *einheit)
{
    if (isnan(w)) {
        strlcpy(z, "–", n);
        return;
    }
    snprintf(z, n, "%.*f%s", stellen, w, einheit);
    char *p = strchr(z, '.');
    if (p) *p = ',';
}
static void gb(char *z, size_t n, float mb, const char *dahinter) { zahl(z, n, mb / 1024, mb < 102400 ? 1 : 0, dahinter); }
static void rate(char *z, size_t n, float kb)
{
    if (kb >= 1000) zahl(z, n, kb / 1024, kb < 102400 ? 1 : 0, " MB/s");
    else zahl(z, n, kb, 0, " KB/s");
}

/* ---- Messwerte ---- */

#define KURVE_W 384
#define KURVE_H 84

static struct { lv_obj_t *prozent, *einheit, *name, *zeile[3], *kurve; lv_image_dsc_t d; uint8_t *px; } s_g[2]; /* Prozessor, Grafikkarte */
static struct { lv_obj_t *wert, *dazu, *balken; } s_kl[4];
static lv_obj_t *s_unten, *s_warte;
static uint32_t s_nr;

/* Linie mit weichem Rand, darunter eine Fläche, die nach unten ausläuft */
static void kurve(uint8_t *px, const uint8_t v[SYS_PC_VERLAUF])
{
    memset(px, 0, KURVE_W * KURVE_H);
    for (int x = 0; x < KURVE_W; x++) {
        const float s = x * (SYS_PC_VERLAUF - 1.0f) / (KURVE_W - 1);
        const int i = LV_MIN((int)s, SYS_PC_VERLAUF - 2);
        if (v[i] > 100 || v[i + 1] > 100) continue;
        const float steil = (v[i + 1] - v[i]) * (KURVE_H - 6) / 100.0f * (SYS_PC_VERLAUF - 1) / (KURVE_W - 1);
        const float y = KURVE_H - 3 - (v[i] + (v[i + 1] - v[i]) * (s - i)) * (KURVE_H - 6) / 100.0f, halb = 1.2f * sqrtf(1 + steil * steil);
        /* An steilen Stellen reicht die Linie nur bis zu den beiden Messwerten */
        const float ya = KURVE_H - 3 - v[i] * (KURVE_H - 6) / 100.0f, yb = KURVE_H - 3 - v[i + 1] * (KURVE_H - 6) / 100.0f;
        const float oben = LV_MAX(y - halb, LV_MIN(ya, yb) - 1.2f), unten = LV_MIN(y + halb, LV_MAX(ya, yb) + 1.2f);
        for (int k = LV_MAX(0, (int)(oben - 1)); k < KURVE_H; k++) {
            const float linie = LV_CLAMP(0, LV_MIN(k - oben, unten - k) + 0.5f, 1), flaeche = k > y ? 0.26f * (KURVE_H - k) / (KURVE_H - y) : 0;
            px[k * KURVE_W + x] = 255 * LV_MAX(linie, flaeche);
        }
    }
}

static void werte_stellen(void)
{
    sys_pc_werte_t *w = malloc(sizeof *w);
    if (!w || !sys_pc_werte(w)) {
        free(w);
        return;
    }
    if (w->nr == s_nr) {
        free(w);
        return;
    }
    s_nr = w->nr;
    char z[96], t[64];
    const float *v = w->wert;
    for (int i = 0; i < 2; i++) {
        zahl(z, sizeof z, v[i ? SYS_PC_GPU : SYS_PC_CPU], 0, "");
        ui_text_setzen(s_g[i].prozent, z);
        ui_setzen(s_g[i].einheit, 128 + i * 440 + 24 + ui_textbreite(z, &ui_sora_200_92), 196);
        ui_text_setzen(s_g[i].name, i ? w->gpu : w->cpu);
        if (!s_g[i].px) continue;
        kurve(s_g[i].px, i ? w->gpu_verlauf : w->cpu_verlauf);
        lv_obj_invalidate(s_g[i].kurve);
    }
    /* Nur was dieser PC auch meldet, von oben her */
    const struct { int karte, wert; float teiler; int stellen; const char *einheit; } ZEILE[] = {
        { 0, SYS_PC_CPU_MHZ, 1000, 2, " GHz" }, { 1, SYS_PC_GPU_TEMP, 1, 0, " °C" }, { 1, SYS_PC_GPU_MHZ, 1000, 2, " GHz" }, { 1, SYS_PC_GPU_WATT, 1, 0, " W" }, { 1, SYS_PC_GPU_LUEFTER, 1, 0, " U/min" },
    };
    int n[2] = { 0 };
    for (size_t i = 0; i < sizeof ZEILE / sizeof *ZEILE; i++) {
        const int k = ZEILE[i].karte;
        if (isnan(v[ZEILE[i].wert]) || n[k] == 3) continue;
        zahl(z, sizeof z, v[ZEILE[i].wert] / ZEILE[i].teiler, ZEILE[i].stellen, ZEILE[i].einheit);
        ui_text_setzen(s_g[k].zeile[n[k]++], z);
    }
    for (int k = 0; k < 2; k++) while (n[k] < 3) ui_text_setzen(s_g[k].zeile[n[k]++], "");
    for (int i = 0; i < 2; i++) {
        const float da = v[i ? SYS_PC_VRAM : SYS_PC_RAM], ganz = v[i ? SYS_PC_VRAM_GESAMT : SYS_PC_RAM_GESAMT];
        gb(z, sizeof z, da, " GB");
        ui_text_setzen(s_kl[i].wert, z);
        gb(t, sizeof t, roundf(ganz / 1024) * 1024, "");
        t[strcspn(t, ",")] = 0;
        snprintf(z, sizeof z, "von %s GB", t);
        ui_text_setzen(s_kl[i].dazu, isnan(ganz) ? "" : z);
        ui_balken_stellen(s_kl[i].balken, isnan(da) || !(ganz > 0) ? 0 : da * 100 / ganz);
    }
    rate(z, sizeof z, v[SYS_PC_EMPFANG]), ui_text_setzen(s_kl[2].wert, z);
    rate(z, sizeof z, v[SYS_PC_SENDEN]), ui_text_setzen(s_kl[2].dazu, z);
    rate(z, sizeof z, v[SYS_PC_LESEN]), ui_text_setzen(s_kl[3].wert, z);
    rate(z, sizeof z, v[SYS_PC_SCHREIBEN]), ui_text_setzen(s_kl[3].dazu, z);
    const int m = isnan(v[SYS_PC_LAUFZEIT]) ? -1 : v[SYS_PC_LAUFZEIT];
    if (m >= 1440) snprintf(t, sizeof t, ", läuft seit %d Tg %d Std", m / 1440, m / 60 % 24);
    else if (m >= 0) snprintf(t, sizeof t, ", läuft seit %d Std %d Min", m / 60, m % 60);
    else t[0] = 0;
    snprintf(z, sizeof z, "Über %s verbunden%s", s_st.ueber_usb ? "USB" : "WLAN", t);
    ui_text_setzen(s_unten, z);
    lv_obj_add_flag(s_warte, LV_OBJ_FLAG_HIDDEN);
    free(w);
}

static void takt(lv_timer_t *t)
{
    sys_pc_stand_t n;
    sys_pc_stand(&n);
    if (n.verbunden != s_st.verbunden || strcmp(n.name, s_st.name) || n.usb_an != s_st.usb_an || n.wlan_an != s_st.wlan_an || n.usb_da != s_st.usb_da || n.ueber_usb != s_st.ueber_usb) ui_neu_zeichnen();
    else if (s_st.verbunden) werte_stellen();
}

static void kurven_weg(lv_event_t *e) { free(lv_event_get_user_data(e)); }

static void zeigen(lv_event_t *e)
{
    s_voll = true;
    ui_neu_zeichnen();
}

static void einstellen(lv_event_t *e)
{
    ui_einstellungen_bereich("PC");
    ui_oeffnen(UI_EINSTELLUNGEN);
}

static lv_obj_t *messwerte(void)
{
    static const uint32_t farbe[] = { UI_AKZENT_BILDSCHIRM, UI_AKZENT_TOOLS };
    static const char *const gross[] = { "Prozessor", "Grafikkarte" }, *const klein[] = { "Arbeitsspeicher", "Grafikspeicher", "Netzwerk", "Laufwerke" };
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_PC);
    ui_kopf(s, s_st.name[0] ? s_st.name : "PC");
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    for (int i = 0; i < 2; i++) {
        const int x = 128 + i * 440, y = 100;
        lv_obj_t *f = ui_flaeche(k, x, y, 424, 232, 0xFFFFFF, 16, 22);
        ui_text(f, x + 20, y + 26, &ui_figtree_600_19, farbe[i], gross[i]);
        s_g[i].name = ui_text_breite(f, x + 136, 268, y + 26, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_RIGHT);
        s_g[i].prozent = ui_text(f, x + 16, y + 92, &ui_sora_200_92, UI_FARBE_TEXT, "–");
        s_g[i].einheit = ui_text(f, x + 84, y + 110, &ui_sora_400_22, UI_FARBE_TEXT_LEISE, "%");
        for (int n = 0; n < 3; n++) s_g[i].zeile[n] = ui_text_rechts(f, x + 264, 140, y + 62 + n * 26, &ui_figtree_600_18, UI_FARBE_TEXT, "");
        ui_flaeche(f, x + 20, y + 222, KURVE_W, 1, 0xFFFFFF, 40, 0);
        s_g[i].px = calloc(1, KURVE_W * KURVE_H);
        s_g[i].d = (lv_image_dsc_t){ .header = { .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .w = KURVE_W, .h = KURVE_H, .stride = KURVE_W }, .data_size = KURVE_W * KURVE_H, .data = s_g[i].px };
        s_g[i].kurve = lv_image_create(f);
        ui_setzen(s_g[i].kurve, x + 20, y + 138);
        lv_obj_set_style_image_recolor(s_g[i].kurve, lv_color_hex(farbe[i]), 0);
        lv_obj_set_style_image_recolor_opa(s_g[i].kurve, LV_OPA_COVER, 0);
        if (s_g[i].px) lv_image_set_src(s_g[i].kurve, &s_g[i].d);
        lv_obj_add_event_cb(s_g[i].kurve, kurven_weg, LV_EVENT_DELETE, s_g[i].px);
    }
    for (int i = 0; i < 4; i++) {
        const int x = 128 + i * 220, y = 346;
        lv_obj_t *f = ui_flaeche(k, x, y, 204, 128, 0xFFFFFF, 16, 22);
        ui_text(f, x + 18, y + 25, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, klein[i]);
        if (i < 2) {
            s_kl[i].wert = ui_text(f, x + 18, y + 58, &ui_sora_600_24, UI_FARBE_TEXT, "–");
            s_kl[i].dazu = ui_text(f, x + 18, y + 84, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "");
            s_kl[i].balken = ui_balken(f, x + 18, y + 104, 168, 8, farbe[i], 0);
            continue;
        }
        static const char *const was[2][2] = { { "Herunter", "Hinauf" }, { "Lesen", "Schreiben" } };
        for (int n = 0; n < 2; n++) ui_text(f, x + 18, y + 62 + n * 36, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, was[i - 2][n]);
        s_kl[i].wert = ui_text_rechts(f, x + 76, 110, y + 62, &ui_figtree_600_18, UI_FARBE_TEXT, "–");
        s_kl[i].dazu = ui_text_rechts(f, x + 76, 110, y + 98, &ui_figtree_600_18, UI_FARBE_TEXT, "–");
    }
    ui_knopf(k, 128, 492, 260, 76, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Bildschirm zeigen", zeigen, NULL);
    s_unten = ui_text_breite(k, 408, 420, 530, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
    ui_knopf(k, 832, 500, 160, 60, 0, &ui_figtree_600_17, "Einstellungen", einstellen, NULL);
    s_warte = ui_text_breite(k, 408, 420, 530, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Wartet auf die ersten Messwerte", LV_TEXT_ALIGN_LEFT);
    ui_seite_fertig(s);
    s_nr = 0;
    werte_stellen();
    ui_seite_takt(s, takt, 250);
    return s;
}

/* ---- Noch kein PC ---- */

static void schalten(lv_event_t *e) { sys_pc_schalten(lv_event_get_user_data(e) != NULL, ui_schalter_an(e)); }

static lv_obj_t *anleitung(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_PC);
    ui_kopf(s, "PC");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    ui_schalterzeile(l, 134, 242, 126, "USB-Kabel", s_st.usb_an, schalten, (void *)1);
    ui_schalterzeile(l, 134, 242, 190, "Über WLAN", s_st.wlan_an, schalten, NULL);
    lv_obj_t *t = ui_text(l, 134, 246, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE,
                          "Das Kabel ist schneller und braucht keine Kopplung.\n\n"
                          "Über WLAN ist alles verschlüsselt. Beim ersten Mal zeigen PC und Display dieselbe Zahl, erst danach darf der PC hinein.");
    lv_obj_set_width(t, 244);
    ui_knopf(l, 126, 508, 258, 62, 0, &ui_figtree_600_19, "Einstellungen", einstellen, NULL);

    const bool usb = s_st.usb_da;
    ui_text(r, 444, 128, &ui_sora_600_24, UI_FARBE_TEXT, usb ? "PC erkannt, das Programm fehlt noch" : "Mit Windows verbinden");
    ui_text(r, 444, 160, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "Bildschirm übertragen und Messwerte des PCs ansehen");
    static const char *const schritt[][2] = {
        { "Programm laden", "SatinOS.exe von github.com/Screase3D/SatinOS/releases" },
        { "Starten", "Es läuft ohne Installation, auch im Hintergrund." },
        { "Verbinden", "Kabel an die Buchse „USB2.0“ oder links WLAN einschalten." },
    };
    for (int i = 0; i < 3; i++) {
        const int y = 196 + i * 124;
        char z[2] = { '1' + i, 0 };
        lv_obj_t *f = ui_flaeche(r, 438, y, 546, 108, 0xFFFFFF, 16, 22);
        const bool fertig = usb && i == 2;
        ui_flaeche(f, 458, y + 30, 48, 48, fertig ? UI_AKZENT_TOOLS : UI_AKZENT_SYSTEM, LV_OPA_COVER, 24);
        if (fertig) ui_icon(f, 482, y + 54, &ui_icon_haken, UI_SCHRIFT_AUF_AKZENT);
        else ui_text_breite(f, 458, 48, y + 54, &ui_figtree_700_20, UI_SCHRIFT_AUF_AKZENT, z, LV_TEXT_ALIGN_CENTER);
        ui_text(f, 526, y + 40, &ui_figtree_600_20, UI_FARBE_TEXT, schritt[i][0]);
        ui_text_breite(f, 526, 446, y + 68, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, fertig ? "Das Kabel steckt." : schritt[i][1], LV_TEXT_ALIGN_LEFT);
    }
    ui_seite_fertig(s);
    ui_seite_takt(s, takt, 250);
    return s;
}

/* ---- Bildschirm des PCs. Die Leisten verschwinden von selbst, ein Tipp holt sie zurück. ---- */

static lv_obj_t *s_bild, *s_tafeln, *s_titel, *s_messung, *s_text;
static lv_image_dsc_t s_d;
static uint32_t s_seit, s_geschaut;
static bool s_da;

static void tafeln(bool an)
{
    lv_obj_set_flag(s_tafeln, LV_OBJ_FLAG_HIDDEN, !an);
    s_seit = lv_tick_get();
}

static void bildschirm_stellen(void)
{
    char z[72];
    sys_pc_stand(&s_st);
    const int m = LV_CLAMP(0, sys_wert("pc_monitor", 0), LV_MAX(0, s_st.monitore - 1));
    if (!s_st.verbunden) s_da = false;
    lv_obj_set_flag(s_bild, LV_OBJ_FLAG_HIDDEN, !s_da);
    ui_text_setzen(s_text, s_da ? "" : s_st.kein_speicher ? "Zu wenig Speicher für das Bild" : s_st.verbunden ? "Wartet auf das Bild" : "Der PC ist nicht mehr verbunden");
    ui_text_setzen(s_titel, s_st.monitore ? s_st.monitor[m] : s_st.name);
    if (s_st.bilder) snprintf(z, sizeof z, "%d Bilder/s, %d,%d MB/s, %d ms", s_st.bilder, s_st.kbyte / 1000, s_st.kbyte % 1000 / 100, s_st.dekodieren_ms);
    else snprintf(z, sizeof z, "%s", s_da ? "Bild steht still" : "");
    ui_text_setzen(s_messung, z);
    if (s_da) lv_display_trigger_activity(NULL); /* wer zuschaut, tippt nicht */
    if (s_da && lv_tick_elaps(s_seit) > 5000) lv_obj_add_flag(s_tafeln, LV_OBJ_FLAG_HIDDEN);
}

static void bild_takt(lv_timer_t *t)
{
    const void *p = sys_pc_bild();
    if (p) {
        ui_bild_setzen(s_bild, &s_d, &(sys_bild_t){ .w = 1024, .h = 600, .punkte = (void *)p });
        if (!s_da) s_da = true, s_geschaut = 0;
    }
    if (s_geschaut && lv_tick_elaps(s_geschaut) < 250) return;
    s_geschaut = lv_tick_get() | 1;
    bildschirm_stellen();
}

static void bild_getippt(lv_event_t *e) { tafeln(lv_obj_has_flag(s_tafeln, LV_OBJ_FLAG_HIDDEN)); }

static void zurueck(lv_event_t *e)
{
    s_voll = false;
    ui_neu_zeichnen();
}

static void naechster(lv_event_t *e)
{
    sys_wert_setzen("pc_monitor", s_st.monitore ? (sys_wert("pc_monitor", 0) + 1) % s_st.monitore : 0);
    wuenschen(true);
    tafeln(true);
    bildschirm_stellen();
}

static void lage(lv_event_t *e)
{
    sys_wert_setzen("pc_lage", (intptr_t)lv_event_get_param(e));
    wuenschen(true);
    tafeln(true);
}

static lv_obj_t *tafel(int x, int y, int w, int h)
{
    lv_obj_t *o = ui_flaeche(s_tafeln, x, y, w, h, 0x18232D, LV_OPA_COVER, h / 2);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE); /* daneben getippt blendet nicht aus */
    return o;
}

static lv_obj_t *bildschirm(void)
{
    static const char *const LAGE[] = { "Einpassen", "Füllen", "Strecken" };
    lv_obj_t *s = ui_seite_beginnen();
    lv_obj_set_style_bg_color(s, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_t *f = ui_flaeche(s, 0, 0, 1024, 600, 0, LV_OPA_TRANSP, 0);
    ui_bei_tipp(f, bild_getippt, NULL);
    s_bild = lv_image_create(f);
    s_text = ui_text_breite(f, 112, 800, 300, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_CENTER);
    s_tafeln = ui_flaeche(s, 0, 0, 1024, 600, 0, LV_OPA_TRANSP, 0);
    lv_obj_t *o = tafel(16, 12, 992, 68);
    ui_iconknopf(o, 52, 46, 52, 0, &ui_icon_links, zurueck, NULL);
    s_titel = ui_text_breite(o, 96, 480, 46, &ui_figtree_600_20, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_LEFT);
    s_messung = ui_text_rechts(o, 600, 380, 46, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "");
    const bool mehrere = s_st.monitore > 1;
    const int x = mehrere ? 172 : 272;
    lv_obj_t *u = tafel(x, 508, mehrere ? 680 : 480, 80);
    ui_auswahl(u, x + 14, 522, 452, LAGE, 3, LV_CLAMP(0, sys_wert("pc_lage", 0), 2), lage);
    if (mehrere) ui_knopf(u, x + 482, 520, 184, 56, 0, &ui_figtree_600_18, "Nächster Monitor", naechster, NULL);
    s_da = false;
    s_geschaut = 0;
    tafeln(true);
    bildschirm_stellen();
    wuenschen(true);
    ui_seite_takt(s, bild_takt, 5);
    return s;
}

lv_obj_t *ui_pc(void)
{
    sys_pc_stand(&s_st);
    lv_obj_t *s = s_voll ? bildschirm() : s_st.verbunden ? messwerte() : anleitung();
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, NULL);
    return s;
}

/* ---- Ein neuer PC fragt über WLAN an. Die Frage erscheint auf jeder Seite, aber nie über der Sperre. ---- */

static lv_obj_t *s_frage;

static void geantwortet(lv_event_t *e)
{
    sys_pc_erlauben(lv_event_get_user_data(e) != NULL);
    lv_obj_delete_async(s_frage);
}
static void frage_weg(lv_event_t *e) { s_frage = NULL; }

void ui_pc_frage(void)
{
    static sys_pc_stand_t st; /* eigener, der Stand oben gehört zur offenen Seite */
    sys_pc_stand(&st);
    if (!st.zahl[0]) {
        if (s_frage) lv_obj_delete(s_frage);
        return;
    }
    if (s_frage) {
        if (ui_gesperrt()) lv_obj_delete(s_frage);
        return;
    }
    if (ui_offen() == UI_RUHEMODUS) ui_wecken();
    if (ui_gesperrt() || ui_offen() == UI_RUHEMODUS) return;
    char z[128];
    lv_obj_t *o = s_frage = ui_flaeche(lv_layer_top(), 0, 0, 1024, 600, 0x04080C, 150, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, frage_weg, LV_EVENT_DELETE, NULL);
    lv_obj_t *t = ui_flaeche(o, 232, 120, 560, 360, 0x18232D, LV_OPA_COVER, 32);
    ui_text(t, 264, 164, &ui_sora_600_24, UI_FARBE_TEXT, "PC verbinden?");
    snprintf(z, sizeof z, "%s möchte sich über WLAN verbinden. Nur erlauben, wenn dort dieselbe Zahl steht.", st.zahl_name[0] ? st.zahl_name : "Ein PC");
    lv_obj_set_width(ui_text(t, 264, 204, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, z), 496);
    snprintf(z, sizeof z, "%.3s %.3s", st.zahl, st.zahl + 3);
    ui_text_breite(t, 264, 496, 314, &ui_sora_200_92, UI_FARBE_TEXT, z, LV_TEXT_ALIGN_CENTER);
    ui_knopf(t, 264, 392, 242, 62, 0, &ui_figtree_600_19, "Ablehnen", geantwortet, NULL);
    ui_knopf(t, 518, 392, 242, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Erlauben", geantwortet, (void *)1);
}
