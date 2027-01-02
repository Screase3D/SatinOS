#include <stddef.h>
size_t __sanitizer_get_current_allocated_bytes(void);
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "attrappen.h"
#include "board.h"
#include "board_bild.h"
#include "driver/ppa.h"
#include "sys_werte.h"
#include "sys_meldung.h"
#include "sys_speicher.h"
#include "sys_lader.h"
#include "ui.h"
#include "ui_intern.h"
static uint32_t tick(void) { return s_tick; }
static uint16_t s_fb[2][1024 * 600] __attribute__((aligned(128))); static const uint16_t *s_px = s_fb[0]; /* was gerade zu sehen ist */
static long s_gezeichnet;
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p) { s_gezeichnet += lv_area_get_size(a); if (lv_display_flush_is_last(d)) s_px = (const uint16_t *)p; lv_display_flush_ready(d); } /* wie esp_lvgl_port */
static lv_point_t s_p; static bool s_druck;
static void lies(void) { while (finger_wartet()) lv_indev_read(lv_indev_get_next(NULL)); }
static void laufen(long ms, int schritt) { for (long t = 0; t < ms; t += schritt) { s_tick += schritt; s_ms += schritt; while (s_ms >= 1000) { s_ms -= 1000; s_jetzt++; } if (s_druck) finger_roh(s_p.x, s_p.y, true); lies(); lv_timer_handler(); } }
static void hoch(void) { s_druck = false; finger_roh(s_p.x, s_p.y, false); }
static void tippen(int x, int y) { s_p = (lv_point_t){ x, y }; s_druck = true; laufen(100, 10); hoch(); laufen(100, 10); }
static void ziehen(int x, int y, int x2, int y2) { s_druck = true; for (int i = 0; i <= 10; i++) { s_p = (lv_point_t){ x + (x2 - x) * i / 10, y + (y2 - y) * i / 10 }; laufen(10, 10); } hoch(); laufen(400, 10); }
static void abrollen(int x, int y, int dx, int dy, int ms) { s_druck = true; for (int i = 0; i <= ms / 10; i++) { s_p = (lv_point_t){ x + dx * i * 10 / ms, y + dy * i * 10 / ms }; laufen(10, 10); } hoch(); laufen(300, 10); }
static void bild(const char *n) { lv_refr_now(NULL); char f[64]; snprintf(f, sizeof f, "aus/%s.raw", n); FILE *o = fopen(f, "wb"); fwrite(s_px, 2, 1024 * 600, o); fclose(o); }
static bool enth(lv_obj_t *o, const char *t) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    if (lv_obj_check_type(o, &lv_label_class) && strstr(lv_label_get_text(o), t)) return true;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) if (enth(lv_obj_get_child(o, i), t)) return true;
    return false; }
static bool da(const char *t) { return enth(lv_screen_active(), t) || enth(lv_layer_top(), t); }
static lv_obj_t *find(lv_obj_t *o, const char *t) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return NULL;
    if (lv_obj_check_type(o, &lv_label_class) && !strcmp(lv_label_get_text(o), t)) return o;
    for (int i = lv_obj_get_child_count(o) - 1; i >= 0; i--) { lv_obj_t *f = find(lv_obj_get_child(o, i), t); if (f) return f; }
    return NULL; }
static int s_fehler;
#define PRUEFE(was, ok) do { const bool o_ = (ok); printf("%s  %s\n", o_ ? "ok    " : "FEHLER", was); s_fehler += !o_; } while (0)
static void tipp(const char *t) { lv_obj_t *o = find(lv_layer_top(), t); if (!o) o = find(lv_screen_active(), t); if (!o) { printf("FEHLER  kein Text \"%s\"\n", t); s_fehler++; return; } lv_obj_update_layout(o); lv_area_t a; lv_obj_get_coords(o, &a); tippen((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2); }
static void tasten(const char *t) { for (; *t; t++) { if (*t == ' ') { tipp("Leerzeichen"); continue; } char z[2] = { *t, 0 }; lv_obj_t *o = find(lv_screen_active(), z); if (!o) { z[0] ^= 32; } tipp(z); } }
static time_t um(int j, int mo, int t, int h, int mi, int s) { struct tm z = { .tm_year = j - 1900, .tm_mon = mo - 1, .tm_mday = t, .tm_hour = h, .tm_min = mi, .tm_sec = s, .tm_isdst = -1 }; return mktime(&z); }
static void texte(lv_obj_t *o) { if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return; if (lv_obj_check_type(o, &lv_label_class)) printf("          [%s]\n", lv_label_get_text(o)); for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) texte(lv_obj_get_child(o, i)); }
/* Gemalte Landschaft als Foto: Himmel, Sonne, drei Bergketten */
typedef struct { int w, h, nr; } motiv_t;
static void motivzeile(int y, uint8_t *z, void *d)
{
    const motiv_t *m = d; const float v = (float)y / m->h; const int ton[3] = { (m->nr * 70 + 210) % 360, (m->nr * 70 + 30) % 360, (m->nr * 70 + 230) % 360 };
    for (int x = 0; x < m->w; x++, z += 3) {
        const float u = (float)x / m->w; uint32_t f = ui_farbton(v < 0.45f ? ton[0] : ton[1]); float k = 0.5f + 0.5f * v;
        const float sx = (u - 0.3f - m->nr * 0.05f) * m->w, sy = (v - 0.3f) * m->h; if (sx * sx + sy * sy < m->h * m->h * 0.008f) f = 0xFFF3D0, k = 1;
        for (int b = 0; b < 3; b++) if (v > 0.45f + b * 0.15f + 0.08f * sinf(u * (5 + b * 3) + b * 2 + m->nr) + 0.03f * sinf(u * 23 + b)) f = ui_farbton(ton[2]), k = 0.55f - b * 0.17f;
        z[0] = (f >> 16) * k; z[1] = (f >> 8 & 255) * k; z[2] = (f & 255) * k; } }
static void foto(const char *p, int w, int h, int nr) { motiv_t m = { w, h, nr }; if (!sys_bild_schreiben(p, w, h, 90, motivzeile, &m)) { printf("FEHLER  Foto %s\n", p); s_fehler++; } }
static bool gibt(const char *p) { return !access(p, F_OK); }
extern bool s_arbeit_lang, s_lader_eng; void arbeit_fertig(void);
int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1); tzset();
    if (system("rm -rf fs && mkdir -p fs/daten fs/sd/Musik/Album fs/sd/SatinOS && echo 'Hallo Welt' > fs/sd/lies.txt && head -c 3000000 /dev/zero > fs/sd/Musik/lied.mp3")) return 1;
    s_jetzt = 5;
    lv_init(); lv_tick_set_cb(tick);
    lv_display_t *d = lv_display_create(1024, 600);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, s_fb[0], s_fb[1], sizeof s_fb[0], LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(d, flush); board_bild_start(d, s_fb[0], s_fb[1]);
    sys_meldung_start(); sys_melden(SYS_MELDUNG_SYSTEM, "Nach einem Fehler neu gestartet", "x");
    s_wl.zustand = SYS_WLAN_STARTET;
    PRUEFE("Start", ui_starten() == ESP_OK);
    laufen(1500, 50); bild("start_ohne_uhr"); PRUEFE("Absturz gemeldet", enth(lv_layer_top(), "Nach einem Fehler")); laufen(6500, 50); sys_meldungen_gelesen();

    /* Ersteinrichtung */
    PRUEFE("Ersteinrichtung beim ersten Start", da("Willkommen bei SatinOS")); bild("ein_0"); tipp("Weiter"); laufen(300, 50); PRUEFE("Funkchip startet noch", da("Funkchip startet")); s_wl.zustand = SYS_WLAN_GETRENNT; laufen(700, 50); bild("ein_1"); PRUEFE("Netze stehen da", da("Neu suchen"));
    s_wl.zustand = SYS_WLAN_VERBUNDEN; laufen(700, 50); tipp("Weiter"); laufen(300, 50); bild("ein_2"); PRUEFE("Zeit", da("Zeitzone")); tipp("Weiter"); laufen(300, 50); bild("ein_3"); tippen(900, 129); laufen(300, 50); tipp("Abbrechen"); laufen(300, 50); PRUEFE("zurück aus der Kalibrierung", da("Ersteinrichtung") && da("Tastatur"));
    tipp("Weiter"); laufen(300, 50); bild("ein_4"); tippen(541 + 184, 190); laufen(300, 50); PRUEFE("Design bleibt im Ablauf", da("Ersteinrichtung") && sys_wert("hintergrund", 0) == 1); tippen(541, 190); laufen(300, 50);
    tipp("Weiter"); laufen(300, 50); tipp("Weiter"); laufen(300, 50); bild("ein_6"); tipp("Los geht's"); laufen(300, 50); PRUEFE("fertig", sys_wert("eingerichtet", 0) == 1 && ui_offen() == UI_START);
    s_jetzt = um(2027, 1, 1, 13, 52, 0); laufen(2000, 50);
    PRUEFE("Uhr gestellt", da("13:52") && da("Freitag, 1. Januar"));
    static const char *const n[] = { "start", "apps", "mitteilungen", "uhr", "tools", "einstellungen", "schnell", "kalender", "aufgaben", "notizen", "rechner", "musik", "rekorder", "dateien", "fotos_leer", "server_leer", "pc_offen" };
    for (int i = 0; i < 17; i++) { ui_oeffnen(i); laufen(1200, 50); bild(n[i]); }

    /* Suche */
    if (system("mkdir -p fs/daten/notizen fs/sd/Fotos && printf 'Einkauf\nMilch und Brötchen' > fs/daten/notizen/00007.txt && touch 'fs/sd/Fotos/Übersicht Küche.jpg'")) return 1;
    for (int i = 0; ui_einstellung(i); i++) { const ui_einstellung_t *e = ui_einstellung(i); ui_einstellung_oeffnen(i); laufen(50, 25); if (!da(e->name)) { printf("FEHLER  Einstellung %s, %s\n", e->bereich, e->name); s_fehler++; } }
    ui_einstellung_oeffnen(6); laufen(100, 25); ui_oeffnen(UI_APPS); laufen(100, 20); tippen(866, 42); laufen(300, 20); bild("suche_leer"); PRUEFE("Suche offen", ui_offen() == UI_SUCHE);
    tasten("touch"); laufen(600, 20); bild("suche_touch"); tipp("Touch prüfen"); laufen(200, 20); bild("suche_ziel"); PRUEFE("Einstellung geöffnet", ui_offen() == UI_EINSTELLUNGEN && da("zeigt Stellen")); tippen(866, 42); laufen(300, 20);
    web_text("BROTCHEN"); laufen(600, 20); PRUEFE("Notiz nach Inhalt", da("Einkauf") && da("Notiz")); tipp("Einkauf"); laufen(200, 20); PRUEFE("Notiz geöffnet", ui_offen() == UI_NOTIZEN && da("Milch")); ui_oeffnen(UI_APPS); laufen(50, 10); tippen(866, 42); laufen(300, 20);
    web_text("ubersicht ku"); laufen(600, 20); PRUEFE("Datei", da("Übersicht Küche.jpg") && da("Fotos")); tipp("Übersicht Küche.jpg"); laufen(200, 20); PRUEFE("Bild gleich in Fotos", ui_offen() == UI_FOTOS && da("Übersicht Küche.jpg")); tippen(52, 46); laufen(200, 20); PRUEFE("zurück zur Suche", ui_offen() == UI_SUCHE && da("ubersicht ku")); ui_oeffnen(UI_APPS); laufen(50, 10); tippen(866, 42); laufen(300, 20); web_text("lies.t"); laufen(600, 20); tipp("lies.txt"); laufen(200, 20); PRUEFE("Datei geöffnet", ui_offen() == UI_DATEIEN && da("lies.txt")); bild("suche_datei"); ui_oeffnen(UI_APPS); laufen(50, 10); tippen(866, 42); laufen(300, 20);
    tasten("t"); laufen(600, 20); tipp("Suchen"); laufen(300, 20); bild("suche_gross"); tippen(500, 52); laufen(100, 20); PRUEFE("Tastatur wieder da", da("Leerzeichen")); tippen(964, 52); laufen(100, 20); tasten("wecker"); laufen(600, 20); tipp("Uhr"); laufen(100, 20); PRUEFE("App über anderes Wort", ui_offen() == UI_UHR);
    { if (system("mkdir -p fs/sd/viel && cd fs/sd/viel && for i in $(seq 4000); do : > datei$i.txt; done")) return 1; ui_oeffnen(UI_SUCHE); laufen(8000, 20); web_text("datei"); laufen(600, 20); PRUEFE("viele Dateien", da("datei")); if (system("rm -r fs/sd/viel")) return 1; }
    { ui_oeffnen(UI_START); laufen(500, 50); size_t vor = __sanitizer_get_current_allocated_bytes(); for (int i = 0; i < 20; i++) { ui_oeffnen(UI_SUCHE); web_text("e"); laufen(60, 20); ui_oeffnen(UI_START); laufen(60, 20); } laufen(500, 50); size_t nach = __sanitizer_get_current_allocated_bytes(); printf("        Suche: %zd Byte mehr\n", nach - vor); PRUEFE("Suche ohne Leck", nach < vor + 4000); }
    if (system("rm -r fs/daten/notizen fs/sd/Fotos")) return 1;

    /* Terminal */
    ui_oeffnen(UI_TERMINAL); laufen(100, 20); tipp("J10"); laufen(50, 10); PRUEFE("Buchse gemerkt", sys_wert("buchse", 0) == 1 && da("GPIO 34"));
    tipp("Neuer Server"); laufen(50, 10); web_text("pi@heimserver"); PRUEFE("Text aus dem Browser", da("pi@heimserver")); tipp("Weiter"); laufen(50, 10); bild("server"); PRUEFE("Server angelegt", sys_server_anzahl() == 1 && da("heimserver") && da("pi"));
    tipp("Neuer Server"); laufen(50, 10); web_text("192.0.2.5:2222"); tipp("Weiter"); laufen(50, 10); tasten("root"); tipp("Speichern"); laufen(50, 10); { sys_server_t v; sys_server(1, &v); PRUEFE("Port erkannt", v.port == 2222 && !strcmp(v.benutzer, "root")); }
    tipp("Name"); laufen(50, 10); for (int i = 0; i < 12; i++) tipp("Löschen"); tasten("router"); tipp("Speichern"); laufen(50, 10); PRUEFE("umbenannt", da("router"));
    tipp("Schlüssel"); laufen(50, 10); tipp("Anzeigen"); laufen(50, 10); tipp("Schlüssel anlegen"); laufen(50, 10); bild("schluessel"); PRUEFE("Schlüssel", da("ecdsa-sha2")); tipp("Zeile als Datei speichern"); laufen(50, 10); tippen(134, 42); laufen(3000, 50); bild("server_schluessel");
    tipp("Löschen"); laufen(50, 10); tipp("Löschen"); laufen(50, 10); PRUEFE("gelöscht", sys_server_anzahl() == 1);
    tipp("Verbinden"); laufen(50, 10); tasten("geheim"); tipp("Verbinden"); laufen(100, 20); bild("term_verbindet"); PRUEFE("verbindet", da("Verbindet mit heimserver"));
    s_term.zustand = SYS_TERM_FRAGT; laufen(100, 20); bild("term_fragt"); s_term.geaendert = true; s_term.zustand = SYS_TERM_VERBINDET; laufen(100, 20); s_term.zustand = SYS_TERM_FRAGT; laufen(100, 20); bild("term_geaendert"); tipp("Neuem Schlüssel vertrauen"); laufen(100, 20); PRUEFE("läuft", s_term.zustand == SYS_TERM_LAEUFT && !da("Vorsicht"));
    term_zeigt("Linux heimserver 6.12.9 aarch64\r\n\r\nLetzte Anmeldung: Fr 1. Jan 13:40\r\n\033[1;32mpi@heimserver\033[0m:\033[1;34m~\033[0m $ ls\r\n\033[1;34mBackup\033[0m  \033[1;34mBilder\033[0m  compose.yml  \033[1;31malt.tar.gz\033[0m  \033[30;42mtmp\033[0m  漢字 größe\r\n\033[1;32mpi@heimserver\033[0m:\033[1;34m~\033[0m $ "); laufen(100, 20); bild("term");
    tipp("l"); tipp("s"); tipp("Enter"); PRUEFE("Tasten", !strcmp(s_gesendet, "ls\r")); s_gesendet[0] = 0; tipp("Strg"); bild("term_strg"); tipp("c"); tipp("c"); tipp("Alt"); tipp("x"); tipp("Esc"); tipp("Tab"); tipp("Löschen"); PRUEFE("Strg, Alt, Esc", !strcmp(s_gesendet, "\003c\033x\033\t\177")); s_gesendet[0] = 0;
    tippen(970 - 74 * 0, 323); tippen(897, 323); PRUEFE("Pfeile", !strcmp(s_gesendet, "\033[C\033[A"));
    for (int i = 1; i <= 60; i++) { char z[40]; snprintf(z, sizeof z, "Zeile %d\r\n", i); term_zeigt(z); } laufen(100, 20); ziehen(400, 60, 400, 240); bild("term_verlauf"); term_zeigt("neu\r\n"); laufen(100, 20); tipp("a"); laufen(50, 10);
    tippen(966, 114); laufen(100, 20); { s_gezeichnet = 0; laufen(3000, 33); printf("        Terminal im Leerlauf: %ld Pixel/s\n", s_gezeichnet / 3); }
    { term_zeigt("\033[?1049h\033[H"); term_zeigt("\033[1;30;46m  PID USER      PR  NI    VIRT    RES  %CPU  %MEM     ZEIT+ BEFEHL              \033[0m\r\n"); for (int i = 0; i < 20; i++) { char z[120]; snprintf(z, sizeof z, "\033[%dm%5d pi        20   0  %6d %6d  %4.1f   %3.1f   0:0%d.12 prozess-%d\033[0m\r\n", i == 3 ? 7 : 0, 100 + i * 37, 9000 + i * 71, 3000 + i * 13, 20.0 / (i + 1), 3.0 / (i + 1), i % 10, i); term_zeigt(z); } term_zeigt("┌─────┬─────┐\r\n│ ✓ ✗ ❯ ⚠ ⠋ │ 85% │\r\n└─────┴─────┘ ▁▂▃▄▅▆▇█"); } laufen(100, 20); bild("term_gross");
    s_gesendet[0] = 0; ziehen(400, 300, 400, 240); PRUEFE("Wischen schickt Pfeile", strstr(s_gesendet, "\033[B") != NULL); term_zeigt("\033[?1000;1006h"); laufen(100, 20); s_gesendet[0] = 0; tippen(126 + 55, 26 + 45); PRUEFE("Mausklick", !strcmp(s_gesendet, "\033[<0;6;3M\033[<0;6;3m")); term_zeigt("\033[?1049l\033[?1000l"); laufen(100, 20);
    ui_oeffnen(UI_START); laufen(300, 50); PRUEFE("läuft weiter", s_term.zustand == SYS_TERM_LAEUFT); ui_oeffnen(UI_TERMINAL); laufen(100, 20); tippen(400, 300); laufen(100, 20); PRUEFE("Tippen holt die Tastatur", da("Enter"));
    tippen(966, 178); laufen(100, 20); bild("befehle"); PRUEFE("Befehle", da("df -h")); tipp("Neuer Befehl"); laufen(50, 10); tasten("top"); tipp("Speichern"); laufen(50, 10); s_gesendet[0] = 0; tipp("df -h"); laufen(50, 10); PRUEFE("Befehl geschickt", !strcmp(s_gesendet, "df -h\r"));
    tippen(966, 242); laufen(100, 20); PRUEFE("Verlauf gespeichert", !access("fs/sd/SatinOS/Terminal 1.txt", 0)); laufen(3000, 50);
    strcpy(s_term.meldung, "Verbindung verloren"); s_term.zustand = SYS_TERM_ENDE; laufen(100, 20); bild("term_ende"); tipp("Neu verbinden"); laufen(50, 10); tasten("geheim"); tipp("Verbinden"); s_term.zustand = SYS_TERM_LAEUFT; laufen(100, 20); tippen(966, 50); laufen(50, 10); bild("term_trennen"); tipp("Trennen"); laufen(200, 20); PRUEFE("zurück zur Auswahl", da("Neuer Server"));
    { ui_oeffnen(UI_START); laufen(500, 50); size_t vor = __sanitizer_get_current_allocated_bytes(); for (int i = 0; i < 20; i++) { ui_oeffnen(UI_TERMINAL); laufen(60, 20); ui_befehle(); laufen(60, 20); ui_oeffnen(UI_START); laufen(60, 20); } laufen(500, 50); size_t nach = __sanitizer_get_current_allocated_bytes(); printf("        Terminal: %zd Byte mehr\n", nach - vor); PRUEFE("Terminal ohne Leck", nach < vor + 4000); }

    /* Bild drehen: was zu sehen ist, muss zu jeder Zeit genau das gedrehte aufrechte Bild sein */
    { ui_oeffnen(UI_UHR); laufen(500, 50); static uint16_t v[1024 * 600]; lv_refr_now(NULL); memcpy(v, s_px, sizeof v); PRUEFE("aufrecht", board_framebuffer() == s_px); board_drehen(true); int falsch = 0; s_ppa_zeilen = 0;
      for (int i = 0; i < 60; i++) { if (i == 15) ui_oeffnen(UI_RECHNER); if (i == 30) ui_oeffnen(UI_START); if (i == 45) ui_hinweis("Drehtest"); laufen(40, 20); const uint16_t *f = board_framebuffer(); for (int j = 0; j < 1024 * 600; j++) falsch += f[j] != s_px[1024 * 600 - 1 - j]; }
      PRUEFE("gedreht", !falsch && board_framebuffer() != s_px); laufen(5000, 50); s_ppa_zeilen = 0; laufen(5000, 50); printf("        gedreht im Leerlauf: %ld Zeilen/s\n", s_ppa_zeilen / 5); bild("gedreht");
      ui_oeffnen(UI_UHR); laufen(500, 50); board_drehen(false); laufen(100, 20); PRUEFE("wieder aufrecht", !memcmp(v, s_px, sizeof v) && board_framebuffer() == s_px); ui_oeffnen(UI_RECHNER); laufen(100, 20); ui_oeffnen(UI_UHR); laufen(500, 50); PRUEFE("bleibt aufrecht", !memcmp(v, s_px, sizeof v)); }

    /* Aufgaben */
    ui_oeffnen(UI_AUFGABEN); laufen(100, 20); tipp("Neue Aufgabe"); laufen(50, 10); tasten("Milch holen"); bild("eingabe"); tipp("Fertig");
    PRUEFE("Aufgabe angelegt", ui_offen() == UI_AUFGABEN && da("Milch holen"));
    static const char *const a[] = { "Fenster putzen", "Steuer vorbereiten", "Reifen wechseln", "Paket abholen" }; for (int i = 0; i < 12; i++) { tipp("Neue Aufgabe"); tasten(a[i % 4]); tipp("Speichern"); }
    PRUEFE("13 offen", ui_aufgaben_offen(NULL, 0) == 13);
    tippen(150, 125); PRUEFE("erledigt", ui_aufgaben_offen(NULL, 0) == 12); bild("aufgaben");
    ui_aufgaben_laden(); PRUEFE("aus der Datei gelesen", ui_aufgaben_offen(NULL, 0) == 12);

    /* Kalender */
    ui_oeffnen(UI_KALENDER); laufen(50, 10); tipp("Neuer Termin"); tasten("Zahnarzt"); tipp("Weiter"); bild("termin"); PRUEFE("Formular", da("Erinnerung") && da("14")); tipp("Speichern");
    PRUEFE("Termin da", da("Zahnarzt") && da("14:00"));
    tipp("15"); tipp("Neuer Termin"); tasten("Putzen"); tipp("Weiter"); tipp("Speichern"); bild("kalender");
    PRUEFE("zweiter Termin", da("Putzen") && da("15. Januar"));
    ui_oeffnen(UI_START); laufen(1200, 50); bild("start"); PRUEFE("Start zeigt Termin", da("Zahnarzt") && da("Heute, 14:00"));
    s_jetzt = um(2027, 1, 1, 13, 49, 58); laufen(4000, 50);
    PRUEFE("Erinnerung als Einblendung", enth(lv_layer_top(), "Zahnarzt") && sys_meldungen_ungelesen() == 1 && s_ton_zuletzt == SYS_TON_HINWEIS); bild("banner");
    laufen(8000, 50); PRUEFE("Einblendung verschwindet", !enth(lv_layer_top(), "Zahnarzt"));
    tippen(54, 178); PRUEFE("Mitteilungen", da("Zahnarzt") && !sys_meldungen_ungelesen()); laufen(50, 10); bild("mitteilungen");

    /* Wecker */
    ui_oeffnen(UI_UHR); laufen(50, 10); tipp("Neuer Wecker"); bild("wecker_neu"); tipp("Speichern"); laufen(100, 10); bild("uhr"); PRUEFE("Wecker da", da("07:00") && da("Montag bis Freitag"));
    char z[40]; PRUEFE("nächster am Montag", ui_wecker_naechster(z, sizeof z) && !strcmp(z, "Mo 07:00")); printf("        %s\n", z);
    ui_schlafen(); laufen(3000, 50); bild("ruhe"); PRUEFE("Ruhe dunkler", s_licht == 30 && da("Wecker Mo 07:00"));
    s_jetzt = um(2027, 1, 4, 6, 59, 58); laufen(4000, 50);
    PRUEFE("Wecker klingelt, Licht an", ui_wecker_klingelt() && s_ton_zuletzt == SYS_TON_WECKER_1 && s_licht == 60); bild("klingelt");
    tipp("Noch 5 Minuten"); laufen(100, 10); PRUEFE("still", !ui_wecker_klingelt()); laufen(302000, 100); PRUEFE("klingelt wieder", ui_wecker_klingelt()); tipp("Aus"); laufen(70000, 100); PRUEFE("bleibt aus", !ui_wecker_klingelt());
    ui_oeffnen(UI_UHR); laufen(50, 10); tipp("Timer"); bild("timer"); tipp("1 Min"); laufen(3000, 50); bild("timer_laeuft"); PRUEFE("Timer läuft", ui_timer_rest() > 50);
    ui_oeffnen(UI_START); laufen(1100, 50); PRUEFE("Start zeigt Timer", da("Timer läuft")); laufen(60000, 50); PRUEFE("Timer klingelt", ui_wecker_klingelt() && da("Timer abgelaufen")); tipp("Aus");
    ui_oeffnen(UI_UHR); laufen(50, 10); tipp("Stoppuhr"); tipp("Starten"); laufen(3330, 30); tipp("Runde"); laufen(2000, 30); tipp("Runde"); bild("stoppuhr"); tipp("Anhalten"); tipp("Weltuhr"); bild("weltuhr");

    /* Notizen */
    ui_oeffnen(UI_NOTIZEN); laufen(50, 10); tipp("Neue Notiz"); tasten("Ideen"); tipp("Zeile"); tasten("erster gedanke. Zweiter"); bild("notiz_schreiben");
    ui_schlafen(); laufen(50, 10); ui_wecken(); laufen(50, 10); PRUEFE("Notiz überlebt den Ruhemodus", da("Ideen") && da("Erster gedanke. Zweiter")); bild("notizen");
    tipp("Bearbeiten"); tasten("x"); tippen(950, 66); PRUEFE("geändert", da("Zweiterx")); tipp("Löschen"); laufen(50, 10); bild("frage"); { lv_obj_t *k = find(lv_layer_top(), "Löschen"); PRUEFE("Rückfrage", k); } tipp("Löschen"); laufen(50, 10); PRUEFE("gelöscht", da("Noch keine Notizen"));
    PRUEFE("Rückfrage weg", !lv_obj_get_child_count(lv_layer_top()));

    /* Rechner */
    ui_oeffnen(UI_RECHNER); laufen(50, 10); static const char *const r[][2] = { { "1 2 + 3 × 4 =", "24" }, { "( 1 + 2 ) × 3 =", "9" }, { "1 ÷ 3 =", "0,3333333333" }, { "9 x² =", "81" }, { "2 0 0 × 1 9 % =", "38" }, { "5 − 8 =", "−3" }, { "1 ÷ 0 =", "Das geht nicht auf" }, { "0 , 1 + 0 , 2 =", "0,3" }, { "7 × − 2 =", "−14" }, { "2 ( 3 + 1 ) =", "8" } };
    for (int i = 0; i < 10; i++) { lv_obj_t *c = find(lv_screen_active(), "C"); PRUEFE("C", c); tipp("C"); char t[40]; strcpy(t, r[i][0]); for (char *p = strtok(t, " "); p; p = strtok(NULL, " ")) { lv_area_t a; static const char *const tt[5][5] = { { "C", "(", ")", "%", "÷" }, { "7", "8", "9", "x²", "×" }, { "4", "5", "6", "<", "−" }, { "1", "2", "3", NULL, "+" }, { "0", "00", ",", NULL, "=" } }; (void)a; for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) if (tt[y][x] && !strcmp(tt[y][x], p)) tippen(485 + x * 113, 236 + y * 75); } char m[80]; snprintf(m, sizeof m, "%s %s", r[i][0], r[i][1]); PRUEFE(m, find(lv_screen_active(), r[i][1])); }
    bild("rechner");

    /* Musik, Rekorder, Dateien */
    ui_oeffnen(UI_MUSIK); laufen(300, 50); tippen(700, 200); laufen(600, 50); bild("musik"); PRUEFE("spielt", s_mu.stelle == 1);
    ui_oeffnen(UI_REKORDER); laufen(200, 50); tippen(255, 390); laufen(3000, 50); bild("rekorder_laeuft"); tippen(255, 390); laufen(400, 50); bild("rekorder"); PRUEFE("Aufnahme da", da("2027-01-04"));
    ui_oeffnen(UI_DATEIEN); laufen(100, 50); tipp("SD-Karte"); laufen(50, 10); bild("dateien"); tipp("lies.txt"); laufen(50, 10); bild("datei"); PRUEFE("Vorschau des Textes", da("Hallo Welt")); tipp("Ansehen"); PRUEFE("Text", da("Hallo Welt")); tipp("Bearbeiten"); laufen(50, 10); tasten("neu"); bild("datei_schreiben"); tippen(950, 66); laufen(50, 10); PRUEFE("Text geändert", ui_offen() == UI_DATEIEN && da("Hallo Welt") && da("neu")); tipp("Zurück");
    tipp("Kopieren"); laufen(50, 10); PRUEFE("Ablage", da("Hier einfügen")); laufen(3000, 50); tipp("Intern"); laufen(50, 10); tipp("Hier einfügen"); laufen(1500, 50); PRUEFE("kopiert", gibt("fs/daten/lies.txt") && gibt("fs/sd/lies.txt") && da("Kopiert")); laufen(7000, 50);
    tipp("SD-Karte"); laufen(50, 10); tipp("lies.txt"); laufen(50, 10); tipp("Umbenennen"); tasten("x"); tipp("Fertig"); PRUEFE("umbenannt", da("lies.txtx")); tipp("Musik"); PRUEFE("Ordner", da("Album") && da("lied.mp3") && da("3,0 MB") && da("SD-Karte/Musik")); tipp("Zurück"); PRUEFE("zurück", da("lies.txtx"));
    /* mehrere, Ordner, Ordnung, Arbeit mit Fortschritt */
    tipp("Neuer Ordner"); laufen(50, 10); tasten("ab"); tipp("Anlegen"); laufen(50, 10); PRUEFE("Ordner angelegt", gibt("fs/sd/Ab") && da("Ab")); tipp("Neuer Ordner"); laufen(50, 10); tasten("ab"); tipp("Anlegen"); laufen(50, 10); PRUEFE("Name vergeben", da("Diesen Namen gibt es hier schon")); laufen(3000, 50);
    if (system("mkdir -p fs/sd/Ab/tief fs/sd/Urlaub && echo eins > fs/sd/Ab/tief/a.txt && echo zwei > fs/sd/b.txt")) return 1;
    foto("fs/sd/Urlaub/IMG_0001.jpg", 1600, 1000, 0); foto("fs/sd/Urlaub/IMG_0002.jpg", 900, 1400, 1); foto("fs/sd/Urlaub/IMG_0003.jpg", 300, 200, 2); for (int i = 4; i < 48; i++) { char p[60]; snprintf(p, sizeof p, "fs/sd/Urlaub/IMG_%04d.jpg", i); foto(p, 320, 200 + i % 3 * 60, i); } if (system("head -c 5000 fs/sd/Urlaub/IMG_0001.jpg > fs/sd/Urlaub/IMG_0009.jpg && echo kein Bild > fs/sd/Urlaub/IMG_0010.jpg && mkdir -p fs/daten/Bilder && cp fs/sd/Urlaub/IMG_0005.jpg fs/daten/Bilder/Haus.jpg")) return 1;
    ui_neu_zeichnen(); laufen(50, 10); tipp("Auswählen"); tipp("Ab"); tipp("b.txt"); bild("dateien_wahl"); PRUEFE("zwei ausgewählt", da("2 ausgewählt")); tipp("Umbenennen"); PRUEFE("nur einzeln", da("genau einem")); laufen(3000, 50); tipp("Verschieben"); laufen(3000, 50); bild("dateien_ablage"); tipp("Urlaub"); laufen(50, 10); PRUEFE("zwei einfügen", da("2 hier einfügen")); s_arbeit_lang = true; tipp("2 hier einfügen"); laufen(400, 50); bild("dateien_arbeit"); PRUEFE("Fortschritt", da("Verschiebt 2 von 3") && da("Urlaub am Meer.jpg")); tipp("Auswählen"); tipp("IMG_0003.jpg"); tipp("Kopieren"); laufen(50, 10); tipp("Hier einfügen"); laufen(50, 10); PRUEFE("nur eine Arbeit zugleich, Ablage bleibt", da("laufende Arbeit") && da("Hier einfügen")); tippen(905, 539); laufen(3000, 50); arbeit_fertig(); s_arbeit_lang = false; laufen(1500, 50); PRUEFE("verschoben", gibt("fs/sd/Urlaub/Ab/tief/a.txt") && gibt("fs/sd/Urlaub/b.txt") && !gibt("fs/sd/Ab") && da("b.txt")); laufen(7000, 50);
    tipp("Nach Name"); laufen(50, 10); PRUEFE("nach Zeit", da("Neueste oben")); tipp("Neueste oben"); laufen(50, 10); bild("dateien_groesse"); PRUEFE("größte zuerst", da("IMG_0001.jpg") || da("IMG_0002.jpg")); tipp("Größte oben"); laufen(50, 10);
    tipp("Auswählen"); tipp("Ab"); ui_neu_zeichnen(); laufen(50, 10); PRUEFE("Auswahl bleibt beim Neuzeichnen", da("1 ausgewählt")); tipp("Löschen"); laufen(50, 10); PRUEFE("Rückfrage zum Ordner", da("samt allem, was darin liegt")); { lv_obj_t *k = find(lv_layer_top(), "Löschen"); PRUEFE("Löschen", k); } tipp("Löschen"); laufen(1500, 50); PRUEFE("Ordner weg", !gibt("fs/sd/Urlaub/Ab") && gibt("fs/sd/Urlaub/b.txt")); laufen(7000, 50);
    tipp("Auswählen"); tipp("Alle"); PRUEFE("alle", da("48 ausgewählt")); tipp("Alle"); PRUEFE("keine", da("0 ausgewählt")); tippen(961, 539); laufen(50, 10); tipp("IMG_0002.jpg"); laufen(200, 10); bild("datei_bild"); PRUEFE("Bildvorschau", da("900 x 1400")); tipp("Anzeigen"); laufen(300, 10); PRUEFE("Vollbild aus Dateien", ui_offen() == UI_FOTOS && da("IMG_0002.jpg") && da("2 von 47")); tippen(52, 46); laufen(200, 10); PRUEFE("zurück zur Datei", ui_offen() == UI_DATEIEN && da("IMG_0002.jpg") && da("Umbenennen")); tippen(467, 539); laufen(50, 10);

    /* Fotos */
    ui_oeffnen(UI_FOTOS); laufen(3000, 20); bild("fotos"); PRUEFE("Alben", da("Urlaub") && da("Bilder") && da("47")); { extern int s_lader_zahl; const int v = s_lader_zahl; laufen(3000, 20); PRUEFE("Vorschauen nur einmal geladen", s_lader_zahl == v); } ziehen(700, 500, 700, 150); laufen(2000, 20); bild("fotos_unten"); ziehen(700, 150, 700, 560); laufen(500, 20);
    { extern bool s_lader_lahm; s_lader_lahm = true; tippen(480, 150); laufen(100, 20); bild("foto_grob"); s_lader_lahm = false; } PRUEFE("sofort etwas zu sehen", da("lädt, 1 von 47") && !da("Wird geladen")); laufen(600, 10); bild("foto"); PRUEFE("Vollbild", da("IMG_0001.jpg") && da("1 von 47")); ziehen(800, 300, 200, 300); laufen(1500, 10); bild("foto_hoch"); PRUEFE("weitergewischt", da("IMG_0002.jpg")); ziehen(200, 300, 800, 300); laufen(1500, 10); PRUEFE("zurückgewischt", da("IMG_0001.jpg")); ziehen(200, 300, 800, 300); laufen(1500, 10); PRUEFE("vor dem ersten ist nichts", da("IMG_0001.jpg"));
    tippen(500, 300); laufen(100, 10); PRUEFE("Tafeln weg", !da("IMG_0001.jpg")); bild("foto_ohne"); tippen(500, 300); laufen(100, 10); s_lader_eng = true; tipp("Vergrößern"); laufen(500, 10); bild("foto_nah"); ziehen(700, 400, 300, 200); bild("foto_nah2"); tippen(500, 300); laufen(600, 10); PRUEFE("zurück aus der Vergrößerung", da("IMG_0001.jpg"));
    sys_wert_setzen("foto_s", 5); tipp("Diashow"); laufen(5600, 20); tippen(500, 300); laufen(100, 10); PRUEFE("Diashow", da("IMG_0002.jpg")); laufen(12000, 50); PRUEFE("angehalten", da("IMG_0002.jpg")); sys_wert_setzen("foto_s", 10);
    for (int i = 0; i < 7; i++) { ziehen(800, 300, 200, 300); laufen(1200, 10); } bild("foto_kaputt"); PRUEFE("kaputtes Bild", da("IMG_0009.jpg")); ziehen(800, 300, 200, 300); laufen(1200, 10); PRUEFE("kein Bild", da("Dieses Bildformat geht nicht")); tipp("Löschen"); laufen(50, 10); tipp("Löschen"); laufen(600, 10); PRUEFE("gelöscht, das nächste steht da", !gibt("fs/sd/Urlaub/IMG_0010.jpg") && da("IMG_0011.jpg") && da("von 46"));
    for (int i = 0; i < 9; i++) { ziehen(200, 300, 800, 300); laufen(1200, 10); } PRUEFE("wieder beim ersten", da("IMG_0001.jpg")); tipp("Als Hintergrund"); laufen(600, 10); PRUEFE("Hintergrund eingerichtet", sys_wert("hintergrund", 0) == UI_HINTERGRUND_EIGENES && gibt("fs/daten/hintergrund.jpg") && da("Neuer Hintergrund")); tippen(52, 46); laufen(3000, 20); PRUEFE("Übersicht", da("Name A bis Z")); tipp("Name A bis Z"); laufen(1500, 20); tippen(480, 150); laufen(600, 10); PRUEFE("andersherum", da("IMG_0047.jpg")); tippen(52, 46); laufen(600, 10); tipp("Name Z bis A"); laufen(300, 10); tipp("Bilder"); laufen(600, 10); bild("fotos_intern"); tipp("Urlaub"); laufen(600, 10);
    ui_oeffnen(UI_START); laufen(1100, 50); bild("start_foto"); ui_einstellungen_bereich("Design"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(300, 10); bild("design_eigen"); ziehen(700, 500, 700, 100); laufen(300, 10); bild("design_unten"); tipp("Übernehmen"); laufen(300, 10); PRUEFE("Farbe aus dem Bild", sys_wert("akzent", 0) == UI_AKZENT_EIGENER && da("Farbton")); bild("design_farbton"); ziehen(700, 200, 700, 500); ziehen(700, 500, 700, 100); laufen(300, 10); tipp("Dicht"); laufen(300, 10); bild("design_dicht"); PRUEFE("dicht", sys_wert("glas", 1) == 2); ui_oeffnen(UI_START); laufen(1100, 50); bild("start_dicht"); sys_wert_setzen("glas", 0); ui_hintergrund_stellen(); ui_neu_zeichnen(); laufen(100, 20); bild("start_klar"); sys_wert_setzen("glas", 1);
    /* Startseite, Leiste, Ruhemodus nach Wunsch */
    if (system("mkdir -p fs/daten/notizen && printf 'Einkauf\nMilch' > fs/daten/notizen/00003.txt")) return 1;
    for (int i = 0; i < UI_KARTEN_GROSS_ANZAHL; i++) { sys_wert_setzen("start_l", i); sys_wert_setzen("start_r", (i + 2) % UI_KARTEN_GROSS_ANZAHL); sys_wert_setzen("start_1", (i + 3) % UI_KARTEN_KLEIN_ANZAHL); sys_wert_setzen("start_2", (i + 4) % UI_KARTEN_KLEIN_ANZAHL); sys_wert_setzen("start_3", (i + 5) % UI_KARTEN_KLEIN_ANZAHL); ui_oeffnen(UI_START); laufen(1300, 50); char f[20]; snprintf(f, sizeof f, "karten%d", i); bild(f); if (i == 2) { tipp("Einkauf"); laufen(50, 10); PRUEFE("Notiz von der Startseite", ui_offen() == UI_NOTIZEN && da("Milch")); } }
    sys_wert_setzen("start_l", 0); sys_wert_setzen("start_r", 1); sys_wert_setzen("start_1", 0); sys_wert_setzen("start_2", 1); sys_wert_setzen("start_3", 2); if (system("rm fs/daten/notizen/00003.txt")) return 1;
    ui_einstellungen_bereich("Startseite"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 20); bild("e_start"); tippen(957, 129); laufen(50, 10); PRUEFE("Karte links gewählt", sys_wert("start_l", 0) == 1); tippen(734, 129); laufen(50, 10); ziehen(700, 500, 700, 100); ziehen(700, 500, 700, 100); laufen(100, 20); bild("e_leiste"); tippen(957, 520); laufen(50, 10); { char z[8]; sys_wert_text("leiste", z, 8); PRUEFE("Leiste geändert", !strcmp(z, "uwfr")); } ui_oeffnen(UI_START); laufen(50, 10); tippen(54, 424); laufen(50, 10); PRUEFE("vierter Platz öffnet den Rechner", ui_offen() == UI_RECHNER); sys_wert_text_setzen("leiste", ""); ui_leiste_platz(-1);
    ui_oeffnen(UI_APPS); laufen(50, 10); tipp("Anordnen"); laufen(50, 10); tipp("Uhr"); laufen(50, 10); bild("apps_ordnen"); tipp("Fotos"); laufen(50, 10); tipp("Fertig"); laufen(50, 10); bild("apps_neu"); { char z[32]; sys_wert_text("app_folge", z, 32); PRUEFE("Apps getauscht", !strncmp(z, "fkanu", 5)); } tipp("Fotos"); laufen(50, 10); PRUEFE("öffnet wieder", ui_offen() == UI_FOTOS); sys_wert_text_setzen("app_folge", "");
    for (int i = 0; i < UI_RUHE_STILE; i++) { sys_wert_setzen("ruhe_stil", i); sys_wert_setzen("ruhe_schwarz", i == 1); ui_oeffnen(UI_RUHEMODUS); laufen(600, 20); char f[20]; snprintf(f, sizeof f, "ruhe%d", i); bild(f); } laufen(20000, 50); tippen(500, 300); laufen(100, 10); sys_wert_setzen("ruhe_stil", 0); sys_wert_setzen("ruhe_schwarz", 0);
    { ui_oeffnen(UI_START); laufen(500, 50); size_t vor = 0; for (int i = 0; i < 12; i++) { if (i == 4) laufen(300, 20), vor = __sanitizer_get_current_allocated_bytes(); ui_oeffnen(UI_FOTOS); laufen(400, 20); tippen(480, 150); laufen(300, 10); if (i & 1) { ui_schlafen(); laufen(100, 20); ui_wecken(); laufen(200, 20); } ui_oeffnen(UI_DATEIEN); laufen(60, 20); ui_oeffnen(UI_START); laufen(60, 20); if (ui_offen() == UI_START) ui_oeffnen(UI_FOTOS); laufen(60, 20); tippen(52, 46); laufen(50, 10); ui_oeffnen(UI_START); laufen(60, 20); } laufen(300, 20); const size_t nach = __sanitizer_get_current_allocated_bytes(); printf("        Fotos: %zd Byte mehr\n", nach - vor); PRUEFE("Fotos ohne Leck", nach <= vor + 400); }
    if (system("cp fs/daten/hintergrund.jpg fs/h.jpg && head -c 300 fs/h.jpg > fs/daten/hintergrund.jpg")) return 1;
    sys_wert_setzen("dunkel", 40); PRUEFE("kaputter Hintergrund hält nichts auf", ui_hintergrund_stellen() == ESP_OK); ui_oeffnen(UI_START); laufen(100, 20); bild("start_ersatz"); if (system("rm fs/daten/hintergrund.jpg")) return 1;
    PRUEFE("fehlender Hintergrund auch nicht", ui_hintergrund_stellen() == ESP_OK); if (system("mv fs/h.jpg fs/daten/hintergrund.jpg")) return 1;
    sys_wert_setzen("hintergrund", 0); sys_wert_setzen("akzent", 0); ui_hintergrund_stellen(); ui_neu_zeichnen(); laufen(100, 20);

    /* Tools */
ui_oeffnen(UI_TOOLS); laufen(6000, 100); bild("tools"); tipp("System"); laufen(40000, 100); bild("system"); tippen(134, 42); PRUEFE("zurück zur Übersicht", da("Gerätetest"));
    tipp("WLAN-Analyse"); laufen(900, 50); bild("funk"); tippen(54, 302); tipp("Netzwerk"); tipp("Starten"); tipp("Suchen"); laufen(900, 50); bild("netz"); tipp("192.0.2.3"); laufen(400, 50); bild("geraet"); PRUEFE("Dienste", da("22 SSH, 80 HTTP, 443 HTTPS")); tippen(134, 42); tipp("I2C"); bild("i2c"); tippen(134, 42);
    { extern int s_aus_s; const int war = ui_offen(); ui_oeffnen(UI_RECHNER); laufen(50, 10); tipp("Umrechnen"); laufen(100, 10); PRUEFE("1 mm", da("0,000001") && da("0,03937008")); tipp("C"); tipp("2"); tipp("5"); tipp(","); tipp("4"); laufen(50, 10); bild("umrechnen"); PRUEFE("25,4 mm sind 1 Zoll", da("25,4 mm") && find(lv_screen_active(), "1")); tipp("Zoll"); laufen(100, 10); PRUEFE("25,4 Zoll", da("645,16"));
      tipp("Temperatur"); laufen(100, 10); tipp("C"); tipp("±"); tipp("4"); tipp("0"); laufen(50, 10); bild("umrechnen_grad"); int gleich = 0; lv_obj_t *o = find(lv_screen_active(), "−40"); gleich = o != NULL; PRUEFE("-40 Grad", gleich && da("−40 °C") && da("233,15")); tipp("Volumen"); laufen(100, 10); bild("umrechnen_vol"); tipp("Rechnen"); laufen(100, 10); PRUEFE("zurück zum Rechner", da("Verlauf"));
      ui_einstellungen_bereich("System"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 10); lv_obj_t *k = NULL; for (int i = 0; i < 6 && !(k = find(lv_screen_active(), "wacht zum nächsten Wecker auf")); i++) ziehen(700, 500, 700, 300); PRUEFE("Ausschalten da", k); lv_obj_scroll_to_view_recursive(k, LV_ANIM_OFF); laufen(50, 10); lv_area_t a; lv_obj_get_coords(k, &a); tippen(a.x1 + 40, a.y1 + 5); laufen(300, 10); bild("ausschalten"); PRUEFE("fragt nach", da("Ausschalten?")); PRUEFE("noch an", s_aus_s < 0);
      lv_obj_t *j = find(lv_layer_top(), "Ausschalten"); PRUEFE("Knopf", j); if (j) { lv_obj_get_coords(j, &a); tippen((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2); } laufen(200, 10); printf("          schläft %d s, Wecker in %d min\n", s_aus_s, ui_wecker_minuten()); PRUEFE("geht aus", s_aus_s >= 0 && (ui_wecker_minuten() < 0) == !s_aus_s); ui_oeffnen(war); laufen(100, 10); }
    /* Diagnose */
    tipp("Gerätetest"); laufen(200, 50); tipp("Alles prüfen"); laufen(300, 50); tipp("Mikrofon prüfen"); laufen(300, 50); bild("test_mikro"); tipp("In Ordnung"); laufen(200, 50);
    tipp("Bild prüfen"); laufen(100, 20); for (int i = 0; i < 6; i++) { if (i == 5) bild("test_grau"); tippen(500, 300); } PRUEFE("Farben beurteilen", da("Waren alle Farben sauber?")); tipp("Problem"); laufen(200, 50);
    tipp("Lautsprecher prüfen"); PRUEFE("links", s_ton_zuletzt == SYS_TON_LINKS); laufen(1500, 50); PRUEFE("rechts", s_ton_zuletzt == SYS_TON_RECHTS); tipp("In Ordnung"); laufen(200, 50);
    tipp("Berührung prüfen"); laufen(100, 50); for (int r = 0; r < 5; r++) { ziehen(10, 30 + r * 60, 1014, 30 + r * 60); } bild("raster"); PRUEFE("halb ausgemalt", da("80")); for (int r = 5; r < 10; r++) ziehen(10, 30 + r * 60, 1014, 30 + r * 60); laufen(200, 50); bild("test"); PRUEFE("Raster voll", da("alle 160 Felder") && da("als Problem gemeldet")); tippen(134, 42);
    tipp("Protokoll"); laufen(200, 50); bild("protokoll"); PRUEFE("ohne Farbcodes", da("I (512) satinos: bereit")); tipp("Letzter Absturz"); laufen(200, 50); PRUEFE("Absturz", da("taskLVGL")); tipp("Absturz löschen"); PRUEFE("gelöscht", da("Bisher kein Absturz.")); tipp("Bericht speichern"); PRUEFE("Bericht", da("Gespeichert: Bericht 1.txt")); laufen(3000, 100); tippen(134, 42);
    tipp("Anschlüsse"); laufen(200, 50); tipp("PWM"); bild("pins"); tipp("GPIO 49"); tipp("Spannung"); laufen(300, 50); bild("pins_messen"); PRUEFE("Spannung", da("1,65 V")); tipp("Ausgang"); tippen(940, 350); PRUEFE("High", da("High")); tipp("Alle freigeben"); PRUEFE("frei", !da("High")); tippen(134, 42);
    tipp("Im Browser"); laufen(200, 50); bild("web_aus"); tipp("Immer an"); PRUEFE("Zeile schaltet Web", sys_wert("web_immer", 0) == 1); tipp("Immer an"); tippen(341, 126); laufen(600, 50); bild("web"); PRUEFE("Code", da("123 456")); tippen(54, 302); PRUEFE("Leiste führt zur Übersicht", da("Anschlüsse"));
    /* Touch: daneben, verrutscht, geschoben, kurz, kalibriert */
    ui_oeffnen(UI_RUHEMODUS); ui_oeffnen(UI_KALENDER); laufen(200, 50); tippen(600, 97 - 20); laufen(50, 10); tipp("Neuer Termin"); laufen(100, 20);
    ui_oeffnen(UI_APPS); laufen(200, 50); tippen(54, 500); PRUEFE("Fangbereich", ui_offen() == UI_EINSTELLUNGEN || ui_offen() == UI_SCHNELLZUGRIFF);
    ui_einstellungen_bereich("Ruhemodus"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(200, 50); { const int v = sys_wert("ruhe_hell", 30); ziehen(957, 293, 957, 202); PRUEFE("Schieben verstellt nichts", sys_wert("ruhe_hell", 30) == v); sys_wert_setzen("ruhe_hell", v); } ui_neu_zeichnen(); laufen(100, 20); { const int v = sys_wert("ruhe_hell", 30); tippen(957, 293); PRUEFE("Tippen schon", sys_wert("ruhe_hell", 30) == v + 5); sys_wert_setzen("ruhe_hell", v); }
    ui_einstellungen_bereich("Anzeige"); ui_neu_zeichnen(); laufen(100, 20); { const int g = sys_wert("gedreht", 0); ziehen(500, 211, 506, 215); PRUEFE("ganze Zeile, leicht verrutscht", sys_wert("gedreht", 0) != g); tippen(500, 211); PRUEFE("und zurück", sys_wert("gedreht", 0) == g); }
    ui_oeffnen(UI_APPS); laufen(100, 20); finger_roh(54, 54, true); finger_roh(54, 54, false); laufen(20, 10); PRUEFE("kurzer Tipp kommt an", ui_offen() == UI_START);
    ui_oeffnen(UI_APPS); finger_roh(54, 54, true); finger_roh(54, 54, false); laufen(100, 10); PRUEFE("Tipp von vor dem Seitenwechsel zählt nicht", ui_offen() == UI_APPS);
    s_daneben_x = 17; s_daneben_y = -9; ui_eichen(); laufen(100, 20); bild("eichen"); tippen(300, 300); PRUEFE("zu weit weg", da("zu weit weg")); for (int i = 0; i < 9; i++) tippen(90 + i % 3 * 422, 80 + i / 3 * 220); laufen(50, 10); tippen(700, 300); bild("eichen_fertig"); PRUEFE("Kalibrierung", da("im Mittel 19 px daneben, jetzt 0 px")); tipp("Übernehmen"); { char z[40]; sys_wert_text("eichung", z, 40); PRUEFE("gemerkt", !strcmp(z, "1000 -170 1000 90")); } s_daneben_x = 5; s_daneben_y = 3; sys_wert_text_setzen("eichung", ""); ui_eichung_laden(); laufen(2700, 50);
    /* Text aus dem Browser */
    ui_oeffnen(UI_AUFGABEN); laufen(100, 20); tipp("Neue Aufgabe"); laufen(50, 10); web_text("Süß"); web_text("\b"); web_text("ß!\n"); laufen(50, 10); PRUEFE("Text aus dem Browser", ui_offen() == UI_AUFGABEN && da("Süß!")); web_text("x");

    /* Ein schneller Wisch direkt neben einem Knopf rollt, wegziehen ohne Rollen löst nichts aus */
    ui_einstellungen_bereich("Startseite"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 20); ziehen(700, 500, 700, 100); { lv_area_t a; lv_obj_get_coords(find(lv_screen_active(), "Unten links"), &a); PRUEFE("Wisch neben dem Knopf rollt", a.y1 < 200); }
    ui_oeffnen(UI_SCHNELLZUGRIFF); laufen(100, 20); { const int v = sys_wert("stoeren", 0); ziehen(390, 170, 390, 560); PRUEFE("weggezogen", sys_wert("stoeren", 0) == v); tippen(390, 170); PRUEFE("getippt", sys_wert("stoeren", 0) != v); sys_wert_setzen("stoeren", v); }
    /* Bildschirmfoto */
    tipp("Im Browser"); laufen(100, 20); PRUEFE("Browserzugriff an", da("läuft")); tipp("Im Browser"); laufen(100, 20); tipp("Bildschirmfoto"); laufen(50, 10); bild("schnell_neu"); PRUEFE("kommt gleich", da("kommt gleich")); ui_oeffnen(UI_KALENDER); laufen(5200, 20); PRUEFE("Bildschirmfoto da", da("Bildschirmfoto gespeichert") && !system("ls fs/sd/SatinOS/Bildschirmfotos/2027-*.jpg > /dev/null")); ui_oeffnen(UI_FOTOS); laufen(3000, 20); tipp("Bildschirmfotos"); laufen(600, 20); bild("fotos_schirm"); PRUEFE("Album dazu", da("Bildschirmfotos")); PRUEFE("Hintergrunddatei nicht dabei", gibt("fs/daten/hintergrund.jpg") && !da("Intern"));
    /* WLAN teilen */
    ui_einstellungen_bereich("WLAN"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); tipp("Zeigen"); laufen(50, 10); bild("teilen"); PRUEFE("QR-Code", da("WLAN teilen") && da("Testnetz")); tipp("Fertig"); laufen(50, 10); PRUEFE("zurück", da("IP-Adresse"));

    /* Einstellungen */
    static const char *const b[] = { "WLAN", "Anzeige", "Ruhemodus", "Design", "Ton", "Wecker", "Mitteilungen", "Bedienung", "Datum und Zeit", "Sicherheit", "Speicher", "System" };
    sys_wert_setzen("abend", 1); ui_licht_werte();
    for (int i = 0; i < 12; i++) { ui_einstellungen_bereich(b[i]); ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 20); char f[20]; snprintf(f, sizeof f, "e%d", i); bild(f); }
    /* Updates stehen in der rechten Karte, die Bereiche links bleiben */
    ui_einstellungen_bereich("Speicher"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); tipp("Updates"); laufen(50, 10); bild("updates"); PRUEFE("Updates in den Einstellungen", ui_offen() == UI_EINSTELLUNGEN && da("Täglich suchen") && da("Speicher"));
    s_up = (sys_update_stand_t){ .zustand = SYS_UPDATE_VERFUEGBAR, .version = "0.5.0-beta.1", .vorab = true, .groesse = 3312345, .notizen = { "Fotos: Bilder von der SD-Karte ansehen, vergrößern und als Hintergrund nehmen", "Dateien: Ordner anlegen, verschieben, mehrere auf einmal", "Startseite und Ruhemodus nach Wunsch", "Bild drehen dreht jetzt auch das Bild" } };
    laufen(400, 50); bild("updates_neu"); PRUEFE("Neuigkeiten", da("Installieren") && da("3,3 MB, signiert")); s_up.zustand = SYS_UPDATE_LAEDT; s_up.prozent = 40; laufen(400, 50); s_up.prozent = 61; laufen(400, 50); bild("updates_laedt"); PRUEFE("Prozent", da("61 %")); s_up = (sys_update_stand_t){ .zustand = SYS_UPDATE_FEHLER, .fehler = "GitHub antwortet nicht" }; laufen(400, 50); PRUEFE("Fehler steht da", da("GitHub antwortet nicht")); s_up = (sys_update_stand_t){ 0 };
    ui_einstellungen_bereich("WLAN"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); ziehen(200, 500, 200, 150); tipp("System"); laufen(50, 10); PRUEFE("System unten in der Liste", da("Werkseinstellungen")); ui_einstellungen_bereich("WLAN"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10);
    ziehen(200, 500, 200, 200); bild("e_gerollt"); ziehen(200, 200, 200, 500);
    ui_einstellungen_bereich("Anzeige"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); { const time_t alt = s_jetzt; s_jetzt = um(2027, 1, 4, 21, 0, 0); laufen(1100, 50); PRUEFE("abends 25 %", s_licht == 25 && ui_helligkeit() == 25); ui_helligkeit_setzen(35, true); PRUEFE("Tageswert bleibt", sys_wert("helligkeit", 60) == 60 && sys_wert("abend_hell", 0) == 35); s_jetzt = um(2027, 1, 5, 8, 0, 0); laufen(1100, 50); PRUEFE("tags wieder hell", s_licht == 60); s_jetzt = alt; laufen(1100, 50); sys_wert_setzen("abend", 0); ui_licht_werte(); }
    ui_einstellungen_bereich("Bedienung"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); tipp("QWERTY"); tipp("Automatisch groß"); PRUEFE("Zeile schaltet", !sys_wert("auto_gross", 1)); ui_oeffnen(UI_AUFGABEN); laufen(50, 10); tipp("Neue Aufgabe"); laufen(50, 10); bild("qwerty"); PRUEFE("klein", da("q")); sys_wert_setzen("qwerty", 0); sys_wert_setzen("auto_gross", 1);
    ui_einstellungen_bereich("WLAN"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); tipp("Öffnen"); laufen(400, 50); bild("netze"); tipp("Netz 1"); laufen(50, 10); tasten("geheimnis"); bild("passwort"); tipp("Verbinden"); PRUEFE("zurück zu WLAN", da("IP-Adresse"));
    tipp("Öffnen"); laufen(100, 20); ziehen(700, 450, 700, 110); ziehen(700, 450, 700, 110); bild("netze_alt"); tipp("Altes Netz"); laufen(50, 10); PRUEFE("vergessen?", da("Netz vergessen?")); tipp("Vergessen"); laufen(600, 50); tipp("Verborgenes Netz"); laufen(50, 10); tasten("heim"); tipp("Weiter"); laufen(50, 10); tasten("geheimnis"); tipp("Verbinden"); laufen(50, 10);
    ui_einstellungen_bereich("Datum und Zeit"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); tipp("Automatisch"); laufen(100, 20); bild("zeit_von_hand"); PRUEFE("von Hand", da("Uhrzeit")); tippen(957, 375); laufen(50, 10); { struct tm t; localtime_r(&s_jetzt, &t); PRUEFE("Tag weiter", t.tm_mday == 5); }
    ui_einstellungen_bereich("Design"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); tippen(711, 200); laufen(200, 20); tippen(549, 512); laufen(200, 20); bild("design"); PRUEFE("Akzent", ui_akzent() == UI_AKZENTE[1]);
    ui_oeffnen(UI_START); laufen(1100, 50); bild("start_blau"); sys_wert_setzen("hintergrund", 4); ui_hintergrund_stellen(); ui_neu_zeichnen(); laufen(100, 20); bild("start_schlicht"); sys_wert_setzen("hintergrund", 0); ui_hintergrund_stellen();

    /* PC */
    ui_oeffnen(UI_APPS); laufen(50, 10); tipp("PC"); laufen(400, 20); bild("pc_ohne"); PRUEFE("Anleitung", ui_offen() == UI_PC && da("Programm laden")); tipp("Über WLAN"); laufen(50, 10); PRUEFE("WLAN an", s_pc.wlan_an); s_pc.usb_da = true; laufen(400, 20); bild("pc_erkannt"); PRUEFE("Kabel erkannt", da("Das Kabel steckt."));
    ui_oeffnen(UI_NOTIZEN); laufen(50, 10); strcpy(s_pc.zahl, "048213"); strcpy(s_pc.zahl_name, "Werkstatt-PC"); laufen(1200, 20); bild("pc_frage"); PRUEFE("Frage auf jeder Seite", enth(lv_layer_top(), "048 213") && enth(lv_layer_top(), "Werkstatt-PC")); tipp("Ablehnen"); laufen(1200, 20); PRUEFE("abgelehnt", s_pc_antwort == 0 && !enth(lv_layer_top(), "048 213"));
    strcpy(s_pc.zahl, "048213"); laufen(1200, 20); s_pc.zahl[0] = 0; laufen(1200, 20); PRUEFE("Frage geht mit dem PC", !enth(lv_layer_top(), "Erlauben")); strcpy(s_pc.zahl, "048213"); ui_schlafen(); laufen(3200, 20); PRUEFE("Frage weckt", enth(lv_layer_top(), "048 213") && ui_offen() == UI_NOTIZEN); tipp("Erlauben"); laufen(50, 10); PRUEFE("erlaubt", s_pc_antwort == 1);
    ui_oeffnen(UI_PC); laufen(50, 10); s_pc.verbunden = true; s_pc.ueber_usb = true; s_pc.seit_s = 7530; s_pc.monitore = 2; strcpy(s_pc.name, "Werkstatt-PC"); strcpy(s_pc.monitor[0], "Dell U2723QE, 3840 x 2160"); strcpy(s_pc.monitor[1], "Monitor 2, 1920 x 1080"); laufen(400, 20); PRUEFE("wartet", da("Wartet auf die ersten Messwerte")); pc_werte(false); laufen(400, 20); bild("pc_wenig"); PRUEFE("fehlende Werte als Strich", da("–") && da("von 32 GB")); pc_werte(true); laufen(400, 20); bild("pc"); PRUEFE("Messwerte", da("4,72 GHz") && da("64 °C") && da("7,2 GB") && da("3,4 MB/s") && da("47,1 MB/s") && da("Seit 2 Std 5 Min über USB verbunden"));
    tipp("Bildschirm zeigen"); laufen(300, 10); bild("pc_wartet"); PRUEFE("bestellt", s_pc_wunsch.bild && s_pc_wunsch.bilder == 30 && da("Wartet auf das Bild")); s_pc.bilder = 29; s_pc.kbyte = 3140; s_pc.dekodieren_ms = 14; for (int i = 0; i < 30; i++) { pc_bild(); laufen(33, 5); } bild("pc_bild"); PRUEFE("Messung", da("29 Bilder/s, 3,1 MB/s, öffnen 14 ms") && da("Dell U2723QE, 3840 x 2160")); tipp("Füllen"); laufen(50, 10); tipp("Nächster Monitor"); laufen(50, 10); PRUEFE("Wünsche", s_pc_wunsch.lage == 1 && s_pc_wunsch.monitor == 1 && da("Monitor 2, 1920 x 1080"));
    for (int i = 0; i < 200; i++) { pc_bild(); laufen(33, 5); } bild("pc_bild_ohne"); PRUEFE("Leisten von selbst weg", !da("Füllen")); tippen(500, 300); laufen(50, 10); PRUEFE("und wieder da", da("Füllen")); laufen(400000, 200); PRUEFE("schläft beim Zuschauen nicht ein", ui_offen() == UI_PC); 
    { /* an LVGL vorbei: stimmt das Bild, und ist danach wieder alles richtig gezeichnet? */ for (int i = 0; i < 200; i++) { pc_bild(); laufen(33, 5); } s_gezeichnet = s_ppa_zeilen = 0; for (int i = 0; i < 30; i++) { pc_bild(); laufen(33, 5); } s_gezeichnet -= s_ppa_zeilen * 1024; int falsch = 0; const uint16_t *soll = pc_punkte(); for (int j = 0; j < 1024 * 600; j++) falsch += soll[j] != s_px[j]; printf("        direkt: %ld Bildpunkte von LVGL, %d falsch\n", s_gezeichnet, falsch); PRUEFE("direkt", !falsch && !s_gezeichnet && s_ppa_zeilen == 18000 && board_framebuffer() == s_px);
      ui_hinweis("Hallo"); laufen(300, 10); bild("pc_hinweis"); PRUEFE("Hinweis über dem Bild", da("Hallo")); for (int i = 0; i < 200; i++) { pc_bild(); laufen(33, 5); } s_gezeichnet = s_ppa_zeilen = 0; for (int i = 0; i < 10; i++) { pc_bild(); laufen(33, 5); } s_gezeichnet -= s_ppa_zeilen * 1024; PRUEFE("danach wieder direkt", !s_gezeichnet);
      board_drehen(true); for (int i = 0; i < 30; i++) { pc_bild(); laufen(33, 5); } falsch = 0; soll = pc_punkte(); for (int j = 0; j < 1024 * 600; j++) falsch += soll[j] != s_px[1024 * 600 - 1 - j]; PRUEFE("direkt gedreht", !falsch); tippen(500, 300); laufen(100, 10); PRUEFE("Leisten gedreht", da("Füllen")); board_drehen(false); laufen(100, 10); }
    s_pc.steuern = 1; laufen(300, 10); for (int i = 0; i < 180; i++) { pc_bild(); laufen(33, 5); } PRUEFE("bedienbar, Leisten weg", !da("Touch")); s_pc_post[0] = 0; tippen(500, 300); PRUEFE("Tipp geht an den PC", !strcmp(s_pc_post, "r500,300 h500,300 ") && !da("Touch")); s_pc_finger_n = 0; ziehen(300, 400, 600, 200); PRUEFE("Ziehen auch", s_pc_finger_n > 5 && strstr(s_pc_post, "h600,200")); s_pc_post[0] = 0; ziehen(500, 5, 500, 200); bild("pc_bedienen"); PRUEFE("Wisch vom Rand", da("Touch") && !s_pc_post[0]); tipp("Maus"); laufen(100, 10); tippen(500, 300); laufen(100, 10); PRUEFE("Tipp daneben schließt nur", !da("Touch") && !s_pc_post[0]); tippen(20, 300); PRUEFE("als Maus", !strcmp(s_pc_post, "r20,300m h20,300m ")); s_pc_post[0] = 0; tippen(1010, 8); PRUEFE("Tipp am oberen Rand", !strcmp(s_pc_post, "r1010,8m h1010,8m ")); laufen(4000, 20);
    { s_pc_post[0] = 0; s_p = (lv_point_t){ 400, 300 }; s_druck = true; laufen(100, 10); } ui_schlafen(); laufen(100, 10); PRUEFE("im Schlaf kein Bild", !s_pc_wunsch.bild && s_pc_frei); PRUEFE("Finger hängt nicht", strstr(s_pc_post, "h400,300m") != NULL); hoch(); laufen(50, 10); ui_wecken(); laufen(100, 10); PRUEFE("danach geht es weiter", s_pc_wunsch.bild && ui_offen() == UI_PC); pc_bild(); laufen(50, 10); s_pc.verbunden = false; laufen(400, 10); bild("pc_weg"); PRUEFE("Verbindung weg", da("Der PC ist nicht mehr verbunden")); tippen(52, 46); laufen(100, 10); PRUEFE("zurück", da("Programm laden") && !s_pc_wunsch.bild && s_pc_frei);
    { s_pc.verbunden = false; laufen(2500, 20); sys_wert_setzen("pc_auf", 1); sys_wert_setzen("pc_heiss", 75); sys_wert_setzen("start_3", 7); ui_oeffnen(UI_RECHNER); laufen(100, 10); s_pc.verbunden = true; laufen(2500, 20); PRUEFE("nicht aus einer App reißen", ui_offen() == UI_RECHNER); s_pc.verbunden = false; ui_oeffnen(UI_START); laufen(2500, 20); bild("start_pc_weg"); PRUEFE("Karte ohne PC", da("nicht verbunden")); s_pc.verbunden = true; laufen(2500, 20); PRUEFE("öffnet von selbst", ui_offen() == UI_PC && da("Prozessor")); ui_oeffnen(UI_START); laufen(1200, 20); bild("start_pc"); PRUEFE("Karte mit PC", da("CPU 37 %")); sys_wert_setzen("pc_auf", 0); sys_wert_setzen("pc_heiss", 0); sys_wert_setzen("start_3", 2);
      ui_oeffnen(UI_PC); laufen(100, 10); laufen(900000, 500); PRUEFE("Messwerte bleiben an", ui_offen() == UI_PC); ui_einstellungen_bereich("PC"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 10); bild("einst_pc_neu"); ui_oeffnen(UI_PC); laufen(100, 10); }
    s_pc.steuern = 0; s_pc.verbunden = true; laufen(400, 20); tipp("Steuern"); laufen(100, 20); bild("pc_pult_aus"); PRUEFE("erst erlauben", da("Erst am PC erlauben")); s_pc.steuern = 1; s_pc.laut = 40; s_pc.stumm = 0; s_pc.mikro_stumm = 1; laufen(400, 20); bild("pc_pult"); PRUEFE("Pult", da("40") && da("Ton aus") && da("Mikro an")); s_pc_post[0] = 0; tipp("Ton aus"); tipp("Mikro an"); tipp("PC sperren"); tippen(724, 298); PRUEFE("Befehle", !strcmp(s_pc_post, "stumm=1 mikro_stumm=0 taste=sperren taste=pause ")); s_pc_post[0] = 0; tippen(408, 182); laufen(300, 20); PRUEFE("Lautstärke", strstr(s_pc_post, "laut=5") && !da("40")); laufen(2000, 20); PRUEFE("der PC hat recht", da("40")); tippen(140, 42); laufen(100, 20); PRUEFE("Pult zu", da("Bildschirm zeigen")); tipp("Steuern"); laufen(100, 20); ui_oeffnen(UI_START); laufen(50, 10); ui_oeffnen(UI_PC); laufen(50, 10); PRUEFE("nicht gemerkt", da("Bildschirm zeigen")); s_pc.verbunden = false; laufen(300, 10);
    /* Ein Tipp, bei dem der Finger abrollt, ist kein Rollen. Ein Wisch bleibt einer. */
    { ui_einstellungen_bereich("Ton"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 10); bild("einst_ton"); ui_einstellungen_bereich("PC"); ui_oeffnen(UI_START); laufen(100, 10); ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 10);
      static const int8_t W[][3] = { { 0, 18, 8 }, { 0, -18, 8 }, { 14, 16, 12 }, { -14, -16, 12 }, { 0, 13, 40 }, { 0, -13, 40 } }; int gut = 0; lv_area_t k, n;
      for (int i = 0; i < 6; i++) { const bool w = s_pc.usb_an; lv_obj_get_coords(find(lv_screen_active(), "Über WLAN"), &n); lv_obj_get_coords(find(lv_screen_active(), "USB-Kabel"), &k); abrollen(k.x1 + 60, (k.y1 + k.y2) / 2, W[i][0], W[i][1], W[i][2] * 10); gut += s_pc.usb_an != w; }
      printf("          %d von 6 abgerollten Tipps\n", gut); PRUEFE("abgerollte Tipps treffen", gut == 6);
      const bool w = s_pc.usb_an, wl = s_pc.wlan_an; abrollen(n.x1 + 60, n.y1 + 10, 0, -60, 60); lv_obj_get_coords(find(lv_screen_active(), "USB-Kabel"), &n); PRUEFE("schneller Wisch rollt", n.y1 < k.y1 - 20); abrollen(700, 300, 0, 200, 300); lv_obj_get_coords(find(lv_screen_active(), "Über WLAN"), &n); abrollen(n.x1 + 60, n.y1 + 10, 0, -40, 400); PRUEFE("Wisch schaltet nichts", s_pc.usb_an == w && s_pc.wlan_an == wl); if (!s_pc.usb_an) tipp("USB-Kabel"); ui_oeffnen(UI_START); laufen(100, 10); }
    s_pc_gekoppelt = 2; ui_einstellungen_bereich("PC"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); bild("e_pc"); tipp("60"); PRUEFE("Bildrate", sys_wert("pc_bilder", 30) == 60); tipp("USB-Kabel"); PRUEFE("USB aus", !s_pc.usb_an); tipp("USB-Kabel"); ziehen(700, 500, 700, 150); laufen(600, 10); tipp("Vergessen"); laufen(50, 10); tipp("Vergessen"); laufen(100, 20); PRUEFE("vergessen", !s_pc_gekoppelt && da("keine"));
    s_pc.verbunden = true; /* für Leerlauf und Speicher unten */

    /* PIN */
    ui_einstellungen_bereich("Sicherheit"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 50); tipp("Einrichten"); laufen(50, 10); tipp("1"); tipp("2"); tipp("3"); tipp("4"); PRUEFE("wiederholen", da("PIN wiederholen")); tipp("1"); tipp("2"); tipp("3"); tipp("4"); PRUEFE("gesetzt", ui_offen() == UI_EINSTELLUNGEN && da("PIN entfernen"));
    ui_schlafen(); laufen(100, 50); tippen(500, 300); laufen(100, 20); PRUEFE("gesperrt", ui_offen() == UI_SPERRE); bild("sperre"); strcpy(s_pc.zahl, "048213"); laufen(1200, 20); PRUEFE("keine Frage über der Sperre", !enth(lv_layer_top(), "048 213")); s_pc.zahl[0] = 0; ui_oeffnen(UI_NOTIZEN); laufen(50, 10); PRUEFE("kein Weg vorbei", ui_offen() == UI_SPERRE);
    for (int i = 0; i < 20; i++) { tipp("9"); } tipp("1"); tipp("2"); tipp("3"); tipp("4"); PRUEFE("nach 5 Fehlern gesperrt", ui_offen() == UI_SPERRE && da("Sekunden warten")); laufen(31000, 100); tipp("1"); tipp("2"); tipp("3"); tipp("4"); PRUEFE("entsperrt, alte Seite", ui_offen() == UI_EINSTELLUNGEN);
    ui_einstellungen_bereich("WLAN"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10); tipp("Zeigen"); laufen(50, 10); PRUEFE("erst die PIN", da("PIN eingeben") && !da("WLAN teilen")); tipp("9"); tipp("9"); tipp("9"); tipp("9"); PRUEFE("falsche PIN zeigt nichts", da("PIN stimmt nicht")); tipp("1"); tipp("2"); tipp("3"); tipp("4"); laufen(50, 10); PRUEFE("mit PIN", da("WLAN teilen")); ui_einstellungen_bereich("Sicherheit"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(50, 10);
    tipp("Entfernen"); laufen(50, 10); { lv_obj_t *k = find(lv_layer_top(), "Entfernen"); PRUEFE("Frage", k); } tipp("Entfernen"); laufen(100, 20); PRUEFE("PIN weg", !da("PIN entfernen"));

    /* Ruhemodus von selbst, Licht aus */
    ui_oeffnen(UI_KALENDER); laufen(100, 50); sys_wert_setzen("licht_aus", 1); ui_licht_werte(); tippen(500, 30); laufen(298000, 100); PRUEFE("nach 4:58 wach", ui_offen() == UI_KALENDER); laufen(4000, 100); PRUEFE("schläft", ui_offen() == UI_RUHEMODUS && s_licht == 30); laufen(62000, 100); PRUEFE("Licht aus", s_licht == 0);
    tippen(500, 300); PRUEFE("wach, alte Seite", ui_offen() == UI_KALENDER && s_licht == 60);
    sys_melden(SYS_MELDUNG_SYSTEM, "Ein ziemlich langer Titel, der sicher nicht ganz", "Und ein Text, der deutlich über die Breite der Einblendung hinausgeht, damit man sieht, wie er endet, ganz bestimmt."); laufen(1100, 50); bild("banner_lang"); laufen(7000, 50);

    char um_[120]; for (int i = 0; i < 119; i++) um_[i] = i % 2 ? 0xA4 : 0xC3; um_[118] = 0; sys_meldung_t mt; sys_melden(SYS_MELDUNG_SYSTEM, um_, um_); sys_meldungen(&mt, 1); PRUEFE("Umlaut bleibt ganz", strlen(mt.titel) % 2 == 0 && strlen(mt.titel) > 30);
    /* Leerlauf: wie viel wird gezeichnet? */
    for (int i = 0; i < 17; i++) { ui_oeffnen(i); laufen(2000, 10); s_gezeichnet = 0; laufen(10000, 10); printf("        %-14s %6ld Bildpunkte je Sekunde im Leerlauf\n", n[i], s_gezeichnet / 10); }
    /* Speicher */
    sys_wert_setzen("ruhe_nach", 0); ui_licht_werte();
    size_t vorher = 0; for (int k = 0; k < 25; k++) { if (k == 5) vorher = __sanitizer_get_current_allocated_bytes(); for (int i = 0; i < 17; i++) { ui_oeffnen(i); laufen(60, 20); } ui_schlafen(); laufen(40, 20); ui_wecken(); laufen(40, 20); }
    size_t nach = __sanitizer_get_current_allocated_bytes(); int t = 0; for (lv_timer_t *l = lv_timer_get_next(NULL); l; l = lv_timer_get_next(l)) t++;
    printf("        Speicher %zu, nach 20 Runden mehr %zu, Timer %d\n", vorher, nach, t); PRUEFE("kein Leck", nach <= vorher + 200);
    (void)texte; printf("%d Fehler\n", s_fehler); return s_fehler;
}
