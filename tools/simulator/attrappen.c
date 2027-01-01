#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "board.h"
#include "attrappen.h"
#include "sys_werte.h"
#include "sys_zeit.h"
#include "sys_netz.h"
#include "sys_pin.h"
#include "sys_speicher.h"
#include "sys_meldung.h"
time_t s_jetzt; uint32_t s_tick; long s_ms; int s_licht = -1, s_ton_zuletzt = -1, s_ton_stopps; bool s_sd_da = true, s_neustart;
time_t time(time_t *t) { if (t) *t = s_jetzt; return s_jetzt; }
int64_t esp_timer_get_time(void) { return s_tick * 1000LL + 1; }
bool board_lvgl_lock(int t) { return true; } void board_lvgl_unlock(void) {} bool board_touch_ok(void) { return true; }
esp_err_t board_backlight_set(int p) { s_licht = p; return 0; }
esp_err_t board_drehen(bool k) { return 0; }
int board_i2c_suchen(uint8_t *a, int n) { a[0] = 0x2F; a[1] = 0x5D; return 2; }
void esp_restart(void) { s_neustart = true; }
static struct { char k[16]; int w; char t[100]; } s_w[64]; static int s_wn;
static int platz(const char *k) { for (int i = 0; i < s_wn; i++) if (!strcmp(s_w[i].k, k)) return i; if (strlen(k) > 15 || s_wn == 64) { printf("FEHLER Schluessel %s\n", k); abort(); } strcpy(s_w[s_wn].k, k); return s_wn++; }
int sys_wert(const char *k, int std) { for (int i = 0; i < s_wn; i++) if (!strcmp(s_w[i].k, k)) return s_w[i].w; return std; }
void sys_wert_setzen(const char *k, int w) { s_w[platz(k)].w = w; }
void sys_wert_text(const char *k, char *z, size_t n) { z[0] = 0; for (int i = 0; i < s_wn; i++) if (!strcmp(s_w[i].k, k)) strlcpy(z, s_w[i].t, n); }
void sys_wert_text_setzen(const char *k, const char *t) { strlcpy(s_w[platz(k)].t, t, 100); }
sys_wlan_stand_t s_wl = { .zustand = SYS_WLAN_VERBUNDEN, .name = "Testnetz", .ip = "192.0.2.10", .rssi = -50 };
void sys_wlan_stand(sys_wlan_stand_t *z) { *z = s_wl; }
int sys_wlan_netze(sys_wlan_netz_t *z, int p) { for (int i = 0; i < 7; i++) { z[i] = (sys_wlan_netz_t){ .rssi = -40 - 7 * i, .offen = i == 3, .bekannt = !i }; sprintf(z[i].name, i ? i == 2 ? "Ein sehr langer Netzname mit 32 Z" : "Netz %d" : "Testnetz", i); } return 7; }
int sys_wlan_punkte(sys_wlan_punkt_t *z, int p) { static const int k[] = { 1, 6, 6, 11, 3, 13, 6, 1 }; for (int i = 0; i < 8; i++) { z[i] = (sys_wlan_punkt_t){ .rssi = -38 - 6 * i, .kanal = k[i], .breit = i == 2, .schutz = "WPA2" }; if (i != 4) sprintf(z[i].name, "Netz %d", i); } return 8; }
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
bool sys_speicher_arbeit(sys_arbeit_t w, const char *v, const char *n) { if (w == SYS_KOPIEREN) { sys_datei_kopieren(v, n); sys_melden(SYS_MELDUNG_SPEICHER, "Kopiert", n); } return true; }
void sys_werkszustand(void) {}
int s_laut_ = 45; void sys_ton(sys_ton_t t) { s_ton_zuletzt = t; } void sys_ton_stopp(void) { s_ton_stopps++; } int sys_ton_laut(void) { return s_laut_; } void sys_ton_laut_setzen(int p) { s_laut_ = p; }
sys_musik_stand_t s_mu = { .stelle = -1, .anzahl = 57, .liste_nr = 1 };
void sys_musik_stand(sys_musik_stand_t *z) { *z = s_mu; } void sys_musik_einlesen(void) {}
bool sys_musik_name(int i, char *z, int n) { snprintf(z, n, "%02d Ein Lied mit Titel %d", i + 1, i); return i < 57; }
static void spiel(const char *t) { s_mu.zustand = SYS_MUSIK_LAEUFT; s_mu.sekunde = 72; s_mu.dauer = 200; strlcpy(s_mu.titel, t, 96); }
void sys_musik_spielen(int i) { char z[96]; s_mu.stelle = i; sys_musik_name(i, z, 96); spiel(z); strcpy(s_mu.interpret, "Die Interpreten"); }
void sys_musik_datei(const char *p) { s_mu.stelle = -1; s_mu.interpret[0] = 0; spiel(p); }
void sys_musik_pause(bool an) { s_mu.zustand = an ? SYS_MUSIK_PAUSE : SYS_MUSIK_LAEUFT; } void sys_musik_weiter(int r) { sys_musik_spielen((s_mu.stelle + r + 57) % 57); }
void sys_musik_springen(int p) { s_mu.sekunde = s_mu.dauer * p / 100; } void sys_musik_aus(void) { s_mu.zustand = SYS_MUSIK_AUS; s_mu.stelle = -1; } void sys_musik_modus(bool z, bool w) { s_mu.zufall = z; s_mu.wiederholen = w; }
static uint32_t s_auf; static char s_aufp[200];
bool sys_aufnahme_start(const char *p) { s_auf = s_tick; strcpy(s_aufp, p); FILE *f = fopen(p, "wb"); if (!f) return false; fseek(f, 64000, SEEK_SET); fputc(0, f); fclose(f); return true; }
void sys_aufnahme_stopp(void) { s_auf = 0; } bool sys_aufnahme_laeuft(int *s, int *p) { *s = s_auf ? (s_tick - s_auf) / 1000 : 0; *p = 60; return s_auf; }
void sys_info(sys_info_t *z) { static int n; n++; *z = (sys_info_t){ .last = { 20 + n * 7 % 30, 40 + n * 13 % 45 }, .intern_frei = 180000, .intern_gesamt = 480000, .psram_frei = 9000000, .psram_gesamt = 31000000, .grad = 47.3, .laufzeit_s = 93784, .takt_mhz = 360, .neustart = "eingeschaltet" }; }
const sys_port_t SYS_PORT_LISTE[SYS_PORTE] = { { 21, "FTP" }, { 22, "SSH" }, { 23, "Telnet" }, { 53, "DNS" }, { 80, "HTTP" }, { 139, "NetBIOS" }, { 443, "HTTPS" }, { 445, "SMB" }, { 1883, "MQTT" }, { 3000, "Web 3000" }, { 3389, "RDP" }, { 5000, "Web 5000" }, { 5900, "VNC" }, { 8006, "Proxmox" }, { 8080, "Web 8080" }, { 9100, "Drucker" } };
static sys_ping_t s_p; void sys_ping_start(const char *z, int v) { strlcpy(s_p.ziel, z, 64); strcpy(s_p.ip, "192.0.2.1"); s_p.laeuft = true; s_p.anzahl = 30; for (int i = 0; i < 30; i++) s_p.ms[i] = i % 11 == 7 ? -1 : 12 + i * 7 % 20; }
void sys_ping_stopp(void) { s_p.laeuft = false; } void sys_ping_stand(sys_ping_t *z) { *z = s_p; }
static sys_scan_t s_s; void sys_scan_start(void) { s_s.anzahl = 23; for (int i = 0; i < 23; i++) s_s.geraete[i] = (sys_geraet_t){ { 192, 0, 2, i + 1 }, { 2, 0, 0, 0, 1, i } }; }
void sys_scan_stand(sys_scan_t *z) { *z = s_s; } void sys_porte_start(const uint8_t i[4]) {} bool sys_porte_stand(uint32_t *o) { *o = 0x52; return false; } bool sys_wecken(const uint8_t m[6]) { return true; }
