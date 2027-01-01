#include <stddef.h>
size_t __sanitizer_get_current_allocated_bytes(void);
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "attrappen.h"
#include "sys_werte.h"
#include "sys_meldung.h"
#include "sys_speicher.h"
#include "ui.h"
#include "ui_intern.h"
static uint32_t tick(void) { return s_tick; }
static uint16_t s_px[1024 * 600];
static long s_gezeichnet;
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p) { s_gezeichnet += lv_area_get_size(a); lv_display_flush_ready(d); }
static lv_point_t s_p; static bool s_druck;
static void lesen(lv_indev_t *i, lv_indev_data_t *d) { d->point = s_p; d->state = s_druck ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED; }
static void laufen(long ms, int schritt) { for (long t = 0; t < ms; t += schritt) { s_tick += schritt; s_ms += schritt; while (s_ms >= 1000) { s_ms -= 1000; s_jetzt++; } lv_timer_handler(); } }
static void tippen(int x, int y) { s_p = (lv_point_t){ x, y }; s_druck = true; laufen(100, 10); s_druck = false; laufen(100, 10); }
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
int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1); tzset();
    if (system("rm -rf fs && mkdir -p fs/daten fs/sd/Musik/Album fs/sd/SatinOS && echo 'Hallo Welt' > fs/sd/lies.txt && head -c 3000000 /dev/zero > fs/sd/Musik/lied.mp3")) return 1;
    s_jetzt = 5;
    lv_init(); lv_tick_set_cb(tick);
    lv_display_t *d = lv_display_create(1024, 600);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, s_px, NULL, sizeof s_px, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(d, flush);
    lv_indev_t *in = lv_indev_create(); lv_indev_set_type(in, LV_INDEV_TYPE_POINTER); lv_indev_set_read_cb(in, lesen);
    sys_meldung_start(); sys_melden(SYS_MELDUNG_SYSTEM, "Nach einem Fehler neu gestartet", "x");
    PRUEFE("Start", ui_starten() == ESP_OK);
    laufen(1500, 50); bild("start_ohne_uhr"); PRUEFE("Absturz gemeldet", enth(lv_layer_top(), "Nach einem Fehler")); laufen(6500, 50); sys_meldungen_gelesen();
    s_jetzt = um(2027, 1, 1, 13, 52, 0); laufen(2000, 50);
    PRUEFE("Uhr gestellt", da("13:52") && da("Freitag, 1. Januar"));
    static const char *const n[] = { "start", "apps", "mitteilungen", "uhr", "tools", "einstellungen", "schnell", "kalender", "aufgaben", "notizen", "rechner", "musik", "rekorder", "dateien", "updates" };
    for (int i = 0; i < 15; i++) { ui_oeffnen(i); laufen(1200, 50); bild(n[i]); }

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
    ui_oeffnen(UI_DATEIEN); laufen(100, 50); tipp("SD-Karte"); laufen(50, 10); bild("dateien"); tipp("lies.txt"); bild("datei"); tipp("Ansehen"); PRUEFE("Text", da("Hallo Welt")); tipp("Zurück"); tipp("In den internen Speicher kopieren"); laufen(1500, 50); PRUEFE("kopiert", da("Kopiert"));
    tipp("Umbenennen"); tasten("x"); tipp("Fertig"); PRUEFE("umbenannt", da("lies.txtx")); tipp("Musik"); PRUEFE("Ordner", da("Album") && da("lied.mp3") && da("3,0 MB")); tipp("Zurück"); PRUEFE("zurück", da("lies.txtx"));

    /* Tools */
    ui_oeffnen(UI_TOOLS); laufen(40000, 100); bild("tools"); tipp("Funk"); laufen(900, 50); bild("funk"); tipp("Netzwerk"); tipp("Starten"); tipp("Suchen"); laufen(900, 50); bild("netz"); tipp("192.0.2.3"); laufen(400, 50); bild("geraet"); PRUEFE("Dienste", da("22 SSH, 80 HTTP, 443 HTTPS")); tipp("I2C"); bild("i2c");

    /* Einstellungen */
    static const char *const b[] = { "WLAN", "Anzeige", "Design", "Ton", "Mitteilungen", "Datum und Zeit", "Sicherheit", "Speicher", "System" };
    ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 50);
    for (int i = 0; i < 9; i++) { tippen(200, 117 + (i < 8 ? i : 9) * 48); laufen(100, 20); char f[20]; snprintf(f, sizeof f, "e%d", i); bild(f); (void)b; }
    tippen(200, 117); tipp("Öffnen"); laufen(400, 50); bild("netze"); tipp("Netz 1"); laufen(50, 10); tasten("geheimnis"); bild("passwort"); tipp("Verbinden"); PRUEFE("zurück zu WLAN", da("IP-Adresse"));
    tippen(200, 117 + 5 * 48); tippen(946, 129); laufen(100, 20); bild("zeit_von_hand"); PRUEFE("von Hand", da("Uhrzeit")); tippen(957, 375); laufen(50, 10); printf("        "); { struct tm t; localtime_r(&s_jetzt, &t); printf("%02d.%02d.\n", t.tm_mday, t.tm_mon + 1); PRUEFE("Tag weiter", t.tm_mday == 5); }
    tippen(200, 117 + 2 * 48); tippen(711, 200); laufen(200, 20); tippen(549, 512); laufen(200, 20); bild("design"); PRUEFE("Akzent", ui_akzent() == UI_AKZENTE[1]);
    ui_oeffnen(UI_START); laufen(1100, 50); bild("start_blau"); sys_wert_setzen("hintergrund", 4); ui_hintergrund_laden(4, 4); ui_neu_zeichnen(); laufen(100, 20); bild("start_schlicht"); ui_hintergrund_laden(0, 0); sys_wert_setzen("hintergrund", 0);

    /* PIN */
    ui_einstellungen_bereich("Sicherheit"); ui_oeffnen(UI_EINSTELLUNGEN); laufen(100, 50); tipp("Einrichten"); laufen(50, 10); tipp("1"); tipp("2"); tipp("3"); tipp("4"); PRUEFE("wiederholen", da("PIN wiederholen")); tipp("1"); tipp("2"); tipp("3"); tipp("4"); PRUEFE("gesetzt", ui_offen() == UI_EINSTELLUNGEN && da("PIN entfernen"));
    ui_schlafen(); laufen(100, 50); tippen(500, 300); laufen(100, 20); PRUEFE("gesperrt", ui_offen() == UI_SPERRE); bild("sperre"); ui_oeffnen(UI_NOTIZEN); laufen(50, 10); PRUEFE("kein Weg vorbei", ui_offen() == UI_SPERRE);
    for (int i = 0; i < 20; i++) { tipp("9"); } tipp("1"); tipp("2"); tipp("3"); tipp("4"); PRUEFE("nach 5 Fehlern gesperrt", ui_offen() == UI_SPERRE && da("Sekunden warten")); laufen(31000, 100); tipp("1"); tipp("2"); tipp("3"); tipp("4"); PRUEFE("entsperrt, alte Seite", ui_offen() == UI_EINSTELLUNGEN);
    tipp("Entfernen"); laufen(50, 10); { lv_obj_t *k = find(lv_layer_top(), "Entfernen"); PRUEFE("Frage", k); } tipp("Entfernen"); laufen(100, 20); PRUEFE("PIN weg", !da("PIN entfernen"));

    /* Ruhemodus von selbst, Licht aus */
    ui_oeffnen(UI_KALENDER); laufen(100, 50); sys_wert_setzen("licht_aus", 1); ui_licht_werte(); tippen(500, 30); laufen(298000, 100); PRUEFE("nach 4:58 wach", ui_offen() == UI_KALENDER); laufen(4000, 100); PRUEFE("schläft", ui_offen() == UI_RUHEMODUS && s_licht == 30); laufen(62000, 100); PRUEFE("Licht aus", s_licht == 0);
    tippen(500, 300); PRUEFE("wach, alte Seite", ui_offen() == UI_KALENDER && s_licht == 60);
    sys_melden(SYS_MELDUNG_SYSTEM, "Ein ziemlich langer Titel, der sicher nicht ganz", "Und ein Text, der deutlich über die Breite der Einblendung hinausgeht, damit man sieht, wie er endet, ganz bestimmt."); laufen(1100, 50); bild("banner_lang"); laufen(7000, 50);

    char um_[120]; for (int i = 0; i < 119; i++) um_[i] = i % 2 ? 0xA4 : 0xC3; um_[118] = 0; sys_meldung_t mt; sys_melden(SYS_MELDUNG_SYSTEM, um_, um_); sys_meldungen(&mt, 1); PRUEFE("Umlaut bleibt ganz", strlen(mt.titel) % 2 == 0 && strlen(mt.titel) > 30);
    /* Leerlauf: wie viel wird gezeichnet? */
    for (int i = 0; i < 15; i++) { ui_oeffnen(i); laufen(2000, 10); s_gezeichnet = 0; laufen(10000, 10); printf("        %-14s %6ld Bildpunkte je Sekunde im Leerlauf\n", n[i], s_gezeichnet / 10); }
    /* Speicher */
    sys_wert_setzen("ruhe_nach", 0); ui_licht_werte();
    size_t vorher = 0; for (int k = 0; k < 25; k++) { if (k == 5) vorher = __sanitizer_get_current_allocated_bytes(); for (int i = 0; i < 15; i++) { ui_oeffnen(i); laufen(60, 20); } ui_schlafen(); laufen(40, 20); ui_wecken(); laufen(40, 20); }
    size_t nach = __sanitizer_get_current_allocated_bytes(); int t = 0; for (lv_timer_t *l = lv_timer_get_next(NULL); l; l = lv_timer_get_next(l)) t++;
    printf("        Speicher %zu, nach 20 Runden mehr %zu, Timer %d\n", vorher, nach, t); PRUEFE("kein Leck", nach <= vorher + 200);
    (void)texte; printf("%d Fehler\n", s_fehler); return s_fehler;
}
