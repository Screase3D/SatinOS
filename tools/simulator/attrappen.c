#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "board.h"
#include "attrappen.h"
#include "board_bild.h"
#include "sys_werte.h"
#include "sys_zeit.h"
#include "sys_netz.h"
#include "sys_pin.h"
#include "sys_speicher.h"
#include "sys_lader.h"
#include "sys_meldung.h"
#include "sys_protokoll.h"
#include "sys_test.h"
#include "sys_web.h"
time_t s_jetzt; uint32_t s_tick; long s_ms; int s_licht = -1, s_ton_zuletzt = -1, s_ton_stopps; bool s_sd_da = true, s_neustart;
time_t time(time_t *t) { if (t) *t = s_jetzt; return s_jetzt; }
int64_t esp_timer_get_time(void) { return s_tick * 1000LL + 1; }
bool board_lvgl_lock(int t) { return true; } void board_lvgl_unlock(void) {} bool board_touch_ok(void) { return true; }
esp_err_t board_backlight_set(int p) { s_licht = p; return 0; }
long s_ppa_zeilen; esp_err_t board_drehen(bool k) { return board_bild_drehen(k); }
/* Wie am Gerät: der Baustein meldet 5 px zu weit rechts und 3 px zu tief, die Eichung zieht es wieder ab */
int s_daneben_x = 5, s_daneben_y = 3; static board_eichung_t s_eich = BOARD_EICHUNG_WERK; static board_finger_t s_fq[400]; static int s_fv, s_fb;
void board_touch_eichen(const board_eichung_t *e) { s_eich = *e; }
bool board_touch_holen(board_finger_t *z) { if (s_fv == s_fb) return false; *z = s_fq[s_fv++ % 400]; return true; }
void board_touch_wecken(void) {}
bool finger_wartet(void) { return s_fv != s_fb; }
void board_touch_melden(int x, int y, bool l) { s_fq[s_fb++ % 400] = (board_finger_t){ x, y, l, s_tick }; }
void finger_roh(int x, int y, bool l) { x += s_daneben_x; y += s_daneben_y; board_touch_melden((x * s_eich.mx + s_eich.vx * 100 + 500) / 1000, (y * s_eich.my + s_eich.vy * 100 + 500) / 1000, l); }
int board_i2c_suchen(uint8_t *a, int n) { a[0] = 0x2F; a[1] = 0x5D; return 2; }
void esp_restart(void) { s_neustart = true; }
static struct { char k[16]; int w; char t[100]; } s_w[96]; static int s_wn;
static int platz(const char *k) { for (int i = 0; i < s_wn; i++) if (!strcmp(s_w[i].k, k)) return i; if (strlen(k) > 15 || s_wn == 96) { printf("FEHLER Schluessel %s\n", k); abort(); } strcpy(s_w[s_wn].k, k); return s_wn++; }
int sys_wert(const char *k, int std) { for (int i = 0; i < s_wn; i++) if (!strcmp(s_w[i].k, k)) return s_w[i].w; return std; }
void sys_wert_setzen(const char *k, int w) { s_w[platz(k)].w = w; }
void sys_wert_text(const char *k, char *z, size_t n) { z[0] = 0; for (int i = 0; i < s_wn; i++) if (!strcmp(s_w[i].k, k)) strlcpy(z, s_w[i].t, n); }
void sys_wert_text_setzen(const char *k, const char *t) { strlcpy(s_w[platz(k)].t, t, 100); }
sys_wlan_stand_t s_wl = { .zustand = SYS_WLAN_VERBUNDEN, .name = "Testnetz", .ip = "192.0.2.10", .rssi = -50 };
void sys_wlan_stand(sys_wlan_stand_t *z) { *z = s_wl; }
int sys_wlan_netze(sys_wlan_netz_t *z, int p) { for (int i = 0; i < 7; i++) { z[i] = (sys_wlan_netz_t){ .rssi = -40 - 7 * i, .offen = i == 3, .bekannt = !i }; sprintf(z[i].name, i ? i == 2 ? "Ein sehr langer Netzname mit 32 Z" : "Netz %d" : "Testnetz", i); } return 7; }
int sys_wlan_punkte(sys_wlan_punkt_t *z, int p) { static const int k[] = { 1, 6, 6, 11, 3, 13, 6, 1 }; for (int i = 0; i < 8; i++) { z[i] = (sys_wlan_punkt_t){ .rssi = -38 - 6 * i, .kanal = k[i], .breit = i == 2, .schutz = "WPA2" }; if (i != 4) sprintf(z[i].name, "Netz %d", i); } return 8; }
int sys_wlan_bekannte(char z[SYS_WLAN_BEKANNTE][33]) { strcpy(z[0], "Testnetz"); strcpy(z[1], "Altes Netz"); return 2; }
void sys_wlan_suchen(void) { s_wl.suche_nr++; }
void sys_wlan_verbinden(const char *n, const char *p) { printf("        verbinden %s / %s\n", n, p ? p : "(gespeichert)"); strlcpy(s_wl.name, n, 33); }
void sys_wlan_vergessen(const char *n) {} void sys_wlan_schalten(bool an) { s_wl.zustand = an ? SYS_WLAN_VERBUNDEN : SYS_WLAN_AUS; }
sys_update_stand_t s_up; void sys_update_stand(sys_update_stand_t *z) { *z = s_up; }
void sys_update_suchen(void) {} void sys_update_installieren(void) {} const char *sys_update_version(void) { return "0.2.0-test"; }
bool sys_update_vorherige(char *z, int p) { return false; } bool sys_update_gescheitert(char *z, int p) { return false; } void sys_update_zurueck(void) {}
/* Zeit: gleiche Regeln wie im echten Code nicht nötig, zwei Zonen genügen */
const char *const SYS_ZONEN_NAMEN[SYS_ZONEN] = { "Berlin", "London", "Lissabon", "Athen", "Istanbul", "Dubai", "Delhi", "Singapur", "Tokio", "Sydney", "New York", "Los Angeles" };
static int s_zone; int sys_zone(void) { return s_zone; } void sys_zone_setzen(int z) { s_zone = z; } void sys_zeit_auto(bool an) { sys_wert_setzen("zeit_auto", an); }
void sys_zeit_stellen(int j, int m, int t, int h, int mi) { struct tm z = { .tm_year = j - 1900, .tm_mon = m - 1, .tm_mday = t, .tm_hour = h, .tm_min = mi, .tm_isdst = -1 }; s_jetzt = mktime(&z); }
void sys_zeit_in(int z, struct tm *d) { time_t t = s_jetzt + z * 3600; localtime_r(&t, d); }
static char s_pin[8]; bool sys_pin_da(void) { return s_pin[0]; } bool sys_pin_stimmt(const char *p) { return !strcmp(p, s_pin); } void sys_pin_setzen(const char *p) { strlcpy(s_pin, p ? p : "", 8); }
const char *sys_pfad_daten(void) { return "fs/daten"; } const char *sys_pfad_sd(void) { return "fs/sd"; }
bool sys_daten_da(void) { return true; } bool sys_sd_da(void) { return s_sd_da; } bool sys_sd_suchen(void) { return s_sd_da; } void sys_sd_auswerfen(void) { s_sd_da = false; }
bool sys_speicher_platz(bool sd, uint64_t *b, uint64_t *g) { if (sd && !s_sd_da) return false; *g = sd ? 31900000000 : 3932160; *b = sd ? 9100000000 : 524288; return true; }
bool s_arbeit_lang; static sys_arbeit_stand_t s_arb; static char *s_arb_liste, s_arb_ziel[360]; /* lang: läuft weiter, bis arbeit_fertig() kommt */
void arbeit_fertig(void) { static const char *const w[] = { "Kopiert", "Verschoben", "Gelöscht" }; const char *f = sys_dateien_arbeit(s_arb.was, s_arb_liste, s_arb_ziel, 1 << 30, &s_arb); free(s_arb_liste); s_arb_liste = NULL; s_arb.laeuft = false; sys_melden(SYS_MELDUNG_SPEICHER, f ? "Nicht fertig geworden" : w[s_arb.was], f ? f : s_arb.name); }
bool sys_speicher_arbeit(sys_arbeit_t w, char *l, const char *z) { if (w >= SYS_SICHERN) return true; if (s_arb.laeuft) { free(l); return false; } s_arb = (sys_arbeit_stand_t){ .laeuft = true, .was = w }; s_arb_liste = l; strlcpy(s_arb_ziel, z ? z : "", 360); if (!s_arbeit_lang) arbeit_fertig(); else { s_arb.stueck = 3; s_arb.nr = 2; s_arb.fertig = 45; s_arb.alle = 100; strcpy(s_arb.name, "Urlaub am Meer.jpg"); } return true; }
bool sys_wlan_passwort(const char *n, char z[65]) { strcpy(z, "ge;heim"); return true; }
void sys_speicher_stand(sys_arbeit_stand_t *z) { *z = s_arb; } void sys_speicher_abbrechen(void) { s_arb.halt = true; }
/* Lader: rechnet sofort, liefert aber erst beim nächsten Nachsehen. Die Zahl sagt, wie viele Aufträge liefen. */
static bool s_lad_da; static sys_bild_t s_lad_b; static sys_bild_fehler_t s_lad_f; int s_lader_zahl; bool s_lader_eng, s_lader_lahm;
bool sys_lader_start(const sys_auftrag_t *a) { if (s_lad_da) return false; sys_auftrag_t k = *a; s_lader_zahl++; if (s_lader_eng) { s_lad_f = SYS_BILD_SPEICHER; s_lad_b = (sys_bild_t){ 0 }; s_lader_eng = false; } else { s_lad_f = sys_lader_arbeit(&k, &s_lad_b); sys_lader_nacharbeit(&k); } return s_lad_da = true; }
bool sys_lader_holen(sys_bild_fehler_t *f, sys_bild_t *b) { if (!s_lad_da || s_lader_lahm) return false; *f = s_lad_f; *b = s_lad_b; s_lad_da = false; return true; }
void sys_lader_abbrechen(bool w) { if (s_lad_da && s_lad_f == SYS_BILD_OK && s_lad_b.punkte) { free(s_lad_b.punkte); s_lad_b = (sys_bild_t){ 0 }; s_lad_f = SYS_BILD_ABGEBROCHEN; } }
void sys_werkszustand(void) {} int s_aus_s = -1; void sys_ausschalten(int s) { s_aus_s = s; }
int s_laut_ = 45; int s_anteil_[3] = { 100, 100, 100 }; int sys_ton_anteil(sys_laut_art_t a) { return s_anteil_[a]; } void sys_ton_anteil_setzen(sys_laut_art_t a, int p, bool m) { s_anteil_[a] = p; } void sys_ton(sys_ton_t t) { s_ton_zuletzt = t; } void sys_ton_stopp(void) { s_ton_stopps++; } int sys_ton_laut(void) { return s_laut_; } void sys_ton_laut_setzen(int p) { s_laut_ = p; }
sys_musik_stand_t s_mu = { .stelle = -1, .anzahl = 57, .liste_nr = 1 };
void sys_musik_stand(sys_musik_stand_t *z) { *z = s_mu; } void sys_musik_einlesen(void) {}
bool sys_musik_name(int i, char *z, int n) { snprintf(z, n, "%02d Ein Lied mit Titel %d", i + 1, i); return i < 57; }
static void spiel(const char *t) { s_mu.zustand = SYS_MUSIK_LAEUFT; s_mu.sekunde = 72; s_mu.dauer = 200; strlcpy(s_mu.titel, t, 96); }
void sys_musik_spielen(int i) { char z[96]; s_mu.stelle = i; sys_musik_name(i, z, 96); spiel(z); strcpy(s_mu.interpret, "Die Interpreten"); }
void sys_musik_datei(const char *p) { s_mu.stelle = -1; s_mu.interpret[0] = 0; spiel(p); }
void sys_musik_pause(bool an) { s_mu.zustand = an ? SYS_MUSIK_PAUSE : SYS_MUSIK_LAEUFT; } void sys_musik_weiter(int r) { sys_musik_spielen((s_mu.stelle + r + 57) % 57); }
void sys_musik_springen(int p) { s_mu.sekunde = s_mu.dauer * p / 100; } void sys_musik_aus(void) { s_mu.zustand = SYS_MUSIK_AUS; s_mu.stelle = -1; } void sys_musik_modus(bool z, bool w) { s_mu.zufall = z; s_mu.wiederholen = w; }
static uint32_t s_auf; static char s_aufp[200];
void sys_ton_wecker(int t, int l, bool s) { s_ton_zuletzt = SYS_TON_WECKER_1 + t; s_weck_laut = l; } int s_weck_laut;
bool sys_aufnahme_start(const char *p) { s_auf = s_tick; if (!p) return true; strcpy(s_aufp, p); FILE *f = fopen(p, "wb"); if (!f) return false; fseek(f, 64000, SEEK_SET); fputc(0, f); fclose(f); return true; }
void sys_aufnahme_stopp(void) { s_auf = 0; } bool sys_aufnahme_laeuft(int *s, int *p) { *s = s_auf ? (s_tick - s_auf) / 1000 : 0; *p = 60; return s_auf; }
void sys_info(sys_info_t *z) { static int n; n++; *z = (sys_info_t){ .last = { 20 + n * 7 % 30, 40 + n * 13 % 45 }, .intern_frei = 180000, .intern_gesamt = 480000, .psram_frei = 9000000, .psram_gesamt = 31000000, .grad = 47.3, .laufzeit_s = 93784, .takt_mhz = 360, .neustart = "eingeschaltet" }; }
const sys_port_t SYS_PORT_LISTE[SYS_PORTE] = { { 21, "FTP" }, { 22, "SSH" }, { 23, "Telnet" }, { 53, "DNS" }, { 80, "HTTP" }, { 139, "NetBIOS" }, { 443, "HTTPS" }, { 445, "SMB" }, { 1883, "MQTT" }, { 3000, "Web 3000" }, { 3389, "RDP" }, { 5000, "Web 5000" }, { 5900, "VNC" }, { 8006, "Proxmox" }, { 8080, "Web 8080" }, { 9100, "Drucker" } };
static sys_ping_t s_p; void sys_ping_start(const char *z, int v) { strlcpy(s_p.ziel, z, 64); strcpy(s_p.ip, "192.0.2.1"); s_p.laeuft = true; s_p.anzahl = 30; for (int i = 0; i < 30; i++) s_p.ms[i] = i % 11 == 7 ? -1 : 12 + i * 7 % 20; }
void sys_ping_stopp(void) { s_p.laeuft = false; } void sys_ping_stand(sys_ping_t *z) { *z = s_p; }
static sys_scan_t s_s; void sys_scan_start(void) { s_s.anzahl = 23; for (int i = 0; i < 23; i++) s_s.geraete[i] = (sys_geraet_t){ { 192, 0, 2, i + 1 }, { 2, 0, 0, 0, 1, i } }; }
void sys_scan_stand(sys_scan_t *z) { *z = s_s; } void sys_porte_start(const uint8_t i[4]) {} bool sys_porte_stand(uint32_t *o) { *o = 0x52; return false; } bool sys_wecken(const uint8_t m[6]) { return true; }
size_t sys_protokoll_lesen(char *z, size_t n) { return snprintf(z, n, "\033[0;32mI (512) satinos: bereit\033[0m\nW (3120) wlan: Empfänger schwach, ein ziemlich langer Eintrag, der über die Breite der Karte hinausgeht und umbrochen wird\nI (4001) web: läuft\n"); }
static bool s_abst = true; char *sys_absturz_bericht(void) { return s_abst ? strdup("Grund: Guru Meditation Error\nTask: taskLVGL\nPC 0x4ff01234\n") : NULL; } void sys_absturz_loeschen(void) { s_abst = false; } const char *sys_absturz_kurz(void) { return ""; }
bool sys_bericht_schreiben(char *p, size_t n) { strlcpy(p, "fs/sd/SatinOS/Bericht 1.txt", n); return true; }
const char *const SYS_TEST_NAMEN[SYS_TESTS] = { "Arbeitsspeicher", "Interner Speicher", "SD-Karte", "Touch-Controller", "Temperaturfühler", "WLAN", "Internet", "Bild", "Berührung", "Lautsprecher", "Mikrofon" };
static sys_test_stand_t s_te[SYS_TESTS]; void sys_test_start(void) { for (int i = 0; i < SYS_TESTS_VON_SELBST; i++) sys_test_eintragen(i, i == 2 ? SYS_TEST_FEHLT : SYS_TEST_GUT, i == 2 ? "keine Karte" : "112 MB/s lesen, 96 MB/s schreiben"); } bool sys_test_laeuft(void) { return false; }
void sys_test_stand(sys_test_stand_t z[SYS_TESTS]) { memcpy(z, s_te, sizeof s_te); } void sys_test_eintragen(sys_test_t i, sys_test_zustand_t z, const char *t) { s_te[i].zustand = z; strlcpy(s_te[i].text, t ? t : "", 72); }
const uint8_t BOARD_PINS[BOARD_PIN_ANZAHL] = { 2, 3, 4, 5, 25, 49, 50, 51, 52, 53, 54 }; static struct { board_pin_t a; int w; } s_pi[BOARD_PIN_ANZAHL];
esp_err_t board_pin_setzen(int i, board_pin_t a, int w) { s_pi[i].a = a; s_pi[i].w = w; return 0; } board_pin_t board_pin_art(int i) { return s_pi[i].a; } int board_pin_lesen(int i) { return s_pi[i].a == BOARD_PIN_FREI ? -1 : s_pi[i].a == BOARD_PIN_MESSEN ? 1653 : s_pi[i].w; } bool board_pin_misst(int i) { return BOARD_PINS[i] >= 49; } bool board_pin_geeicht(void) { return true; }
static bool s_wan; static sys_web_bedienung_t s_wb; void sys_web_schalten(bool an) { s_wan = an; } void sys_web_abmelden(void) {} void sys_web_bedienung(const sys_web_bedienung_t *b) { s_wb = *b; } void web_text(const char *t) { s_wb.text(t); }
void sys_web_stand(sys_web_stand_t *z) { *z = (sys_web_stand_t){ .an = s_wan, .laeuft = s_wan, .adresse = "http://192.0.2.10", .code = "123456", .angemeldet = 1, .rest_min = 30 }; }

/* Terminal: der echte Emulator, aber niemand am anderen Ende */
const char *const BOARD_BUCHSEN[2] = { "J2: TX an GPIO 47, RX an GPIO 48", "J10: TX an GPIO 34, RX an GPIO 33" };
sys_term_stand_t s_term; char s_gesendet[4000]; static vt_t *s_vt; static int s_tsp = 80, s_tze = 24;
static sys_server_t s_srv[SYS_SERVER_MAX]; static int s_srvn; static char s_zeile[SYS_SCHLUESSEL_ZEILE];
int sys_server_anzahl(void) { return s_srvn; } bool sys_server(int i, sys_server_t *z) { if (i < 0 || i >= s_srvn) return false; *z = s_srv[i]; return true; }
bool sys_server_setzen(int i, const sys_server_t *s) { if (i > s_srvn || i >= SYS_SERVER_MAX) return false; s_srv[i] = *s; if (i == s_srvn) s_srvn++; return true; }
void sys_server_loeschen(int i) { memmove(&s_srv[i], &s_srv[i + 1], (s_srvn-- - i - 1) * sizeof *s_srv); }
void sys_schluessel_zeile(char *z, size_t n) { strlcpy(z, s_zeile, n); } bool sys_schluessel_neu(void) { strcpy(s_zeile, "ecdsa-sha2-nistp256 AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBEXAMPLEONLYexampleonlyEXAMPLEONLYexampleonlyEXAMPLEONLYexampleonlyEXAMPLEONLYexampleonlyEXAM= satinos"); return true; }
void sys_abdruck_text(const uint8_t a[32], char z[52]) { strcpy(z, "SHA256:BeispielBeispielBeispielBeispielBeispielBei"); }
static void antwort(void *e, const char *t, size_t n) { sys_term_senden(t, n); }
static bool anfang(bool ser, int nr, const char *n) { vt_weg(s_vt); s_vt = vt_neu(s_tsp, s_tze, 200, antwort, NULL); s_term = (sys_term_stand_t){ .zustand = SYS_TERM_VERBINDET, .seriell = ser, .nr = nr }; strlcpy(s_term.name, n, 40); s_gesendet[0] = 0; return true; }
bool sys_term_ssh(int i, const char *p) { printf("        ssh %s@%s:%d %s\n", s_srv[i].benutzer, s_srv[i].adresse, s_srv[i].port, p ? p : "(gespeichert)"); return anfang(false, i, s_srv[i].name); }
bool sys_term_seriell(int b, int baud, sys_zeilenende_t e) { (void)e; char n[40]; snprintf(n, 40, "Buchse %d, %d Baud", b, baud); anfang(true, b, n); s_term.zustand = SYS_TERM_LAEUFT; return true; }
void sys_term_vertrauen(bool ja) { s_term.zustand = ja ? SYS_TERM_LAEUFT : SYS_TERM_ENDE; if (!ja) strcpy(s_term.meldung, "Abgebrochen"); }
void sys_term_trennen(void) { if (s_term.zustand && s_term.zustand != SYS_TERM_ENDE) { s_term.zustand = SYS_TERM_ENDE; strcpy(s_term.meldung, "Getrennt"); } }
void sys_term_schliessen(void) { if (s_term.zustand != SYS_TERM_ENDE) return; vt_weg(s_vt); s_vt = NULL; s_term.zustand = SYS_TERM_AUS; }
void sys_term_stand(sys_term_stand_t *z) { *z = s_term; } void term_zeigt(const char *t) { vt_schreiben(s_vt, t, strlen(t)); }
void sys_term_senden(const char *t, size_t n) { const size_t l = strlen(s_gesendet); if (s_term.zustand == SYS_TERM_LAEUFT && l + n < sizeof s_gesendet) { memcpy(s_gesendet + l, t, n); s_gesendet[l + n] = 0; } }
void sys_term_taste(vt_taste_t t, bool a, bool s) { char z[16]; sys_term_senden(z, vt_taste(s_vt, t, a, s, z)); }
bool sys_term_maus(int k, int x, int y, bool d) { char z[32]; const int n = vt_maus(s_vt, k, x, y, d, z); sys_term_senden(z, n); return n; }
void sys_term_groesse(int x, int y) { s_tsp = x; s_tze = y; if (s_vt) vt_groesse(s_vt, x, y); }
const vt_t *sys_term_sperren(void) { return s_vt; } void sys_term_freigeben(void) {}
bool sys_wlan_hat_bekannte(void) { return false; }

/* PC: das Protokoll prüft pc/test.py, hier geht es um die Oberfläche */
sys_pc_stand_t s_pc = { .usb_an = true, .steuern = -1, .laut = -1, .stumm = -1, .mikro_stumm = -1 }; char s_pc_post[400]; int s_pc_finger_n;
void sys_pc_finger(sys_pc_finger_t w, int x, int y, bool m) { if (w == SYS_PC_BEWEGT) { s_pc_finger_n++; return; } const size_t l = strlen(s_pc_post); snprintf(s_pc_post + l, sizeof s_pc_post - l, "%c%d,%d%s ", w ? 'r' : 'h', x, y, m ? "m" : ""); }
void sys_pc_befehl(const char *n, const char *w) { const size_t l = strlen(s_pc_post); snprintf(s_pc_post + l, sizeof s_pc_post - l, "%s=%s ", n, w); }
 sys_pc_wunsch_t s_pc_wunsch; int s_pc_antwort = -1, s_pc_gekoppelt; bool s_pc_frei = true;
static sys_pc_werte_t s_pcw; static uint16_t *s_pcb[2]; static int s_pc_neu = -1, s_pc_i;
void sys_pc_schalten(bool usb, bool an) { *(usb ? &s_pc.usb_an : &s_pc.wlan_an) = an; }
void sys_pc_stand(sys_pc_stand_t *z) { *z = s_pc; }
void sys_pc_wuenschen(const sys_pc_wunsch_t *w) { s_pc_wunsch = *w; }
const void *sys_pc_bild(void) { const int i = s_pc_neu; s_pc_neu = -1; return i < 0 ? NULL : s_pcb[i]; }
void sys_pc_bild_weg(void) { s_pc_frei = true; s_pc_neu = -1; }
void sys_pc_erlauben(bool ja) { s_pc_antwort = ja; s_pc.zahl[0] = 0; }
int sys_pc_gekoppelte(char n[SYS_PC_GEKOPPELTE][33]) { for (int i = 0; i < s_pc_gekoppelt; i++) snprintf(n[i], 33, "%s", i ? "Notebook" : "Werkstatt-PC"); return s_pc_gekoppelt; }
void sys_pc_vergessen(void) { s_pc_gekoppelt = 0; }
bool sys_pc_werte(sys_pc_werte_t *z) { if (!s_pc.verbunden || !s_pcw.nr) return false; *z = s_pcw; return true; }
void pc_werte(bool alle)
{
    const float W[SYS_PC_WERTE] = { 37.4f, 4720, 12083, 32690, 82.6f, 64.3f, 2610, 187.2f, 1240, 7340, 16384, 3482, 212, 0, 48230, 4512 };
    for (int i = 0; i < SYS_PC_WERTE; i++) s_pcw.wert[i] = alle || i == SYS_PC_CPU || i == SYS_PC_RAM || i == SYS_PC_RAM_GESAMT ? W[i] : NAN;
    strcpy(s_pcw.cpu, "Ryzen 7 7800X3D 8-Core"); strcpy(s_pcw.gpu, alle ? "GeForce RTX 4070 Ti SUPER" : "");
    for (int i = 0; i < SYS_PC_VERLAUF; i++) { s_pcw.cpu_verlauf[i] = i < 20 ? 255 : 30 + 25 * sin(i / 9.0) + i * 7 % 11; s_pcw.gpu_verlauf[i] = alle ? i < 60 ? 4 + i % 3 : 82 + i * 5 % 13 : 255; }
    s_pcw.nr++;
}
void pc_bild(void)
{
    s_pc_i ^= 1; if (!s_pcb[s_pc_i]) s_pcb[s_pc_i] = malloc(1024 * 600 * 2);
    for (int y = 0; y < 600; y++) for (int x = 0; x < 1024; x++) s_pcb[s_pc_i][y * 1024 + x] = y > 560 ? 0x2104 : (x - 200) / 500 == 0 && x > 200 && y > 90 && y < 420 ? y < 120 ? 0x4208 : 0xFFFF : (x >> 6) << 11 | (y >> 4) << 5 | 20;
    s_pc_neu = s_pc_i; s_pc_frei = false;
}
const uint16_t *pc_punkte(void) { return s_pcb[s_pc_i]; }
