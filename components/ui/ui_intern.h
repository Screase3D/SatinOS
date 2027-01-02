/* Bausteine, die sich alle Bildschirme teilen. Maße in Bildschirm-Pixeln.
 * Alles hier läuft nur im LVGL-Task, deshalb ohne Sperren. */
#pragma once

#include <time.h>

#include "esp_err.h"
#include "lvgl.h"
#include "sys_lader.h"
#include "ui_assets.h"
#include "ui_farben.h"

/* ---- Hintergrund und Seiten (ui_hintergrund.c) ---- */

#define UI_HINTERGRUND_ANZAHL 5
#define UI_HINTERGRUND_EIGENES UI_HINTERGRUND_ANZAHL /* ein Foto */
#define UI_AKZENT_ANZAHL 7
#define UI_AKZENT_EIGENER UI_AKZENT_ANZAHL            /* frei gewählter Farbton */
extern const char *const UI_HINTERGRUENDE[UI_HINTERGRUND_ANZAHL];
extern const uint32_t UI_AKZENTE[UI_AKZENT_ANZAHL];
/* Lädt Hintergrund und Akzentfarbe nach den gespeicherten Einstellungen: scharf und als Glas (weich, mit Füllung) ins PSRAM */
esp_err_t ui_hintergrund_stellen(void);
bool ui_hintergrund_eigenes_da(char *pfad, size_t platz);
void ui_hintergrund_foto(const char *pfad); /* ein Foto zum Hintergrund machen, dauert ein paar Sekunden im Hintergrund */
int ui_hintergrund_farbton(void);           /* auffälligster Farbton des Bildes, -1 wenn es grau ist */
uint32_t ui_farbton(int grad);
void ui_seiten_vergessen(void);             /* gibt bis zu 10 MB fertiger Seitenbilder frei. Sie entstehen bei Bedarf neu. */

/* Seite aufbauen: beginnen, Flächen anlegen, fertig. Glas und Schatten landen im Hintergrundbild der Seite. */
lv_obj_t *ui_seite_beginnen(void);
void ui_seite_glas(int x, int y, int w, int h, int radius);
/* Wie box-shadow in CSS */
void ui_seite_schatten(int x, int y, int w, int h, int radius, int versatz_y, int weite, uint32_t farbe, int deckkraft);
void ui_seite_fertig(lv_obj_t *seite);
/* Ruft takt regelmäßig auf, solange die Seite besteht */
void ui_seite_takt(lv_obj_t *seite, lv_timer_cb_t takt, int ms);

/* ---- Bilder im Hintergrund laden (ui_bild.c) ---- */

typedef void (*ui_bild_da_t)(int nr, sys_bild_fehler_t f, sys_bild_t *bild); /* b->punkte gehört dann dem Empfänger */
/* Bestellt ein Bild. Läuft gerade ein anderes, wird es abgebrochen und meldet das auch. */
void ui_bild_holen(ui_bild_da_t da, int nr, const char *pfad, int w, int h, bool fuellen, bool vorschau);
void ui_bild_auftrag(ui_bild_da_t da, int nr, const sys_auftrag_t *a);
bool ui_bild_frei(void);                   /* nichts bestellt, nichts in Arbeit */
void ui_bild_weg(ui_bild_da_t da);         /* dieser Empfänger bekommt nichts mehr */
void ui_bild_setzen(lv_obj_t *o, lv_image_dsc_t *d, const sys_bild_t *b); /* o darf fehlen */

/* ---- Finger (ui_finger.c, ui_eichung.c) ---- */

lv_indev_t *ui_finger_start(void);
#define UI_ABBRECHBAR LV_OBJ_FLAG_USER_1 /* Knopf, der nicht auslöst, wenn der Finger vor dem Loslassen wegzieht */
void ui_finger_neue_seite(void); /* Tipper von vorher gelten nicht mehr */
void ui_eichung_laden(void);
void ui_eichen(void);      /* Vollbild: Touch kalibrieren */
void ui_touchraster(void); /* Vollbild: tote Stellen suchen */

/* ---- Bausteine (ui_bausteine.c) ---- */

/* Glasfläche an absoluter Position. Sie steht fest, weil sie im Hintergrundbild steckt. */
lv_obj_t *ui_glas(lv_obj_t *seite, int x, int y, int w, int h, int radius);
/* Kind an absolute Bildschirmposition setzen. Ein Rand des Elternobjekts muss vorher gesetzt sein. */
void ui_setzen(lv_obj_t *o, int x, int y);

lv_obj_t *ui_flaeche(lv_obj_t *eltern, int x, int y, int w, int h, uint32_t farbe, lv_opa_t deckkraft, int radius);
/* Durchsichtiger Bereich, der sich senkrecht schieben lässt */
lv_obj_t *ui_rollfeld(lv_obj_t *eltern, int x, int y, int w, int h);
/* Text, dessen Zeile bei mitte_y zentriert ist. x ist absolut. */
lv_obj_t *ui_text(lv_obj_t *eltern, int x, int mitte_y, const lv_font_t *schrift, uint32_t farbe, const char *text);
/* Text mit fester Breite. Zu langer Text endet mit Punkten. */
lv_obj_t *ui_text_breite(lv_obj_t *eltern, int x, int w, int mitte_y, const lv_font_t *schrift, uint32_t farbe,
                         const char *text, lv_text_align_t lage);
lv_obj_t *ui_text_rechts(lv_obj_t *eltern, int x, int w, int mitte_y, const lv_font_t *schrift, uint32_t farbe,
                         const char *text);
int ui_textbreite(const char *text, const lv_font_t *schrift);
lv_obj_t *ui_icon(lv_obj_t *eltern, int mitte_x, int mitte_y, const lv_image_dsc_t *icon, uint32_t farbe);
/* Runder Knopf aus Glas mit Text. farbe 0 heißt Glas, sonst gefüllt mit dunkler Schrift. Liefert den Knopf. */
lv_obj_t *ui_knopf(lv_obj_t *eltern, int x, int y, int w, int h, uint32_t farbe, const lv_font_t *schrift,
                   const char *text, lv_event_cb_t tipp, void *daten);
void ui_knopf_text(lv_obj_t *knopf, const char *text);
/* Runder Knopf mit Icon, sonst wie ui_knopf */
lv_obj_t *ui_iconknopf(lv_obj_t *eltern, int mitte_x, int mitte_y, int groesse, uint32_t farbe, const lv_image_dsc_t *icon,
                       lv_event_cb_t tipp, void *daten);
void ui_iconknopf_bild(lv_obj_t *knopf, const lv_image_dsc_t *icon);
/* Schalter 70 x 44. Meldet LV_EVENT_VALUE_CHANGED, der Zustand steht in LV_STATE_CHECKED. */
lv_obj_t *ui_schalter(lv_obj_t *eltern, int x, int mitte_y, bool an, lv_event_cb_t geaendert, void *daten);
/* Name links, Schalter rechts, die ganze Breite reagiert */
lv_obj_t *ui_schalterzeile(lv_obj_t *eltern, int x, int w, int mitte_y, const char *name, bool an, lv_event_cb_t geaendert, void *daten);
void ui_zeile_reagiert(lv_obj_t *flaeche, lv_obj_t *element);
void ui_schalter_stellen(lv_obj_t *schalter, bool an);
bool ui_schalter_an(lv_event_t *e);
lv_obj_t *ui_regler(lv_obj_t *eltern, int x, int mitte_y, int w, int von, int bis, int wert, lv_event_cb_t geaendert);
/* Balken ohne Bedienung. Breite des Inhalts mit ui_balken_stellen(), 0 bis 100 */
lv_obj_t *ui_balken(lv_obj_t *eltern, int x, int y, int w, int h, uint32_t farbe, int prozent);
void ui_balken_stellen(lv_obj_t *balken, int prozent);
/* Gleich breite Felder nebeneinander, Höhe 52. gewaehlt bekommt den Index als lv_event_get_param(). */
lv_obj_t *ui_auswahl(lv_obj_t *eltern, int x, int y, int w, const char *const *namen, int anzahl, int aktiv,
                     lv_event_cb_t gewaehlt);
/* Dasselbe für die Zeilen der Einstellungen: Breite nach dem Text, Höhe 50, endet bei rechts */
lv_obj_t *ui_auswahl_rechts(lv_obj_t *eltern, int rechts, int mitte_y, const char *const *namen, int anzahl, int aktiv,
                            lv_event_cb_t gewaehlt);
/* Minus, Wert, Plus. Gedrückt halten zählt weiter. text macht aus dem Wert die Anzeige, geaendert bekommt ihn als Param. */
typedef void (*ui_schritt_text_t)(int wert, char *ziel, size_t platz);
lv_obj_t *ui_schritte(lv_obj_t *eltern, int rechts, int mitte_y, int w, int wert, int von, int bis, int schritt, bool rundum,
                      ui_schritt_text_t text, lv_event_cb_t geaendert, void *daten);
/* Reiter oben rechts, enden bei rechts */
void ui_reiter(lv_obj_t *seite, int rechts, const char *const *namen, int anzahl, int aktiv, lv_event_cb_t gewaehlt);
void ui_bei_tipp(lv_obj_t *o, lv_event_cb_t tipp, void *daten);
void ui_text_setzen(lv_obj_t *label, const char *text); /* zeichnet nur neu, wenn sich etwas ändert */

typedef struct {
    int stand;      /* ändert sich jede Minute, 0 solange die Uhr nicht gestellt ist */
    char uhr[24];   /* dann nur Striche */
    char datum[40];
    struct tm tm;
} ui_zeit_t;
void ui_zeit(ui_zeit_t *ziel);
extern const char *const UI_TAGE[7], *const UI_TAGE_KURZ[7], *const UI_MONATE[12]; /* Sonntag zuerst */
void ui_groesse_text(uint64_t bytes, char *ziel, size_t platz);

/* ---- Liste (ui_liste.c): beliebig viele Einträge, aber nur so viele Objekte, wie Zeilen zu sehen sind ---- */

typedef struct {
    const lv_image_dsc_t *icon;
    uint32_t farbe;         /* des Icons, 0 heißt Textfarbe */
    char titel[136], unter[136], rechts[40];
    const lv_image_dsc_t *aktion; /* Knopf rechts */
    bool aktiv, blass;
} ui_eintrag_t;
typedef void (*ui_liste_fuellen_t)(int nr, ui_eintrag_t *ziel);
typedef enum { UI_MITTE, UI_ICON, UI_AKTION } ui_teil_t; /* wo der Finger lag */
typedef void (*ui_liste_tipp_t)(int nr, ui_teil_t teil);
lv_obj_t *ui_liste(lv_obj_t *eltern, int x, int y, int w, int h, int zeilenhoehe, ui_liste_fuellen_t fuellen, ui_liste_tipp_t tipp);
void ui_liste_anzahl(lv_obj_t *liste, int anzahl); /* füllt auch alle sichtbaren Zeilen neu */
void ui_liste_zeigen(lv_obj_t *liste, int nr);     /* hinrollen */

/* Die zwei üblichen Aufteilungen. Seiten mit gleicher Aufteilung teilen sich ein Hintergrundbild. */
#define UI_KARTE_GANZ   112, 84, 896, 500, 28
#define UI_KARTE_LINKS  112, 84, 286, 500, 28
#define UI_KARTE_RECHTS 414, 84, 594, 500, 28

/* ---- Bereiche und Apps (ui_leiste.c, ui_apps.c) ---- */

typedef enum {
    UI_START, UI_APPS, UI_MITTEILUNGEN, UI_UHR, UI_TOOLS, UI_EINSTELLUNGEN, UI_SCHNELLZUGRIFF, UI_KALENDER, UI_AUFGABEN, UI_NOTIZEN, UI_RECHNER, UI_MUSIK, UI_REKORDER, UI_DATEIEN, UI_FOTOS, UI_TERMINAL, UI_PC, UI_SUCHE,
    UI_RUHEMODUS, UI_SPERRE, UI_BEREICHE
} ui_bereich_t;

typedef struct { const char *name; const lv_image_dsc_t *icon, *gross; uint32_t farbe; } ui_app_t;
const ui_app_t *ui_app(ui_bereich_t bereich); /* NULL, wenn es kein Symbol in der App-Übersicht hat */

/* Ein fester Buchstabe je App für die Einstellungen. UI_BEREICHE, wenn es ihn nicht gibt. */
ui_bereich_t ui_app_kennung(char kennung);
char ui_app_kennung_von(ui_bereich_t bereich);
int ui_apps_liste(const uint8_t **folge); /* alle Apps in der Reihenfolge ab Werk */
#define UI_LEISTE_FREI 4
ui_bereich_t ui_leiste_platz(int i);      /* -1 liest die Einstellung neu */

void ui_leiste(lv_obj_t *seite, ui_bereich_t aktiv);
/* Titel oben, rechts Uhr und WLAN. Liefert die x-Stelle, an der freie Knöpfe enden dürfen. */
/* Wie ui_kopf, aber der Titel führt mit einem Pfeil davor zurück */
int ui_kopf_zurueck(lv_obj_t *seite, const char *titel, lv_event_cb_t zurueck);
int ui_kopf(lv_obj_t *seite, const char *titel);
void ui_kopf_takt(void);
void ui_oeffnen(ui_bereich_t bereich);
void ui_neu_zeichnen(void);    /* offene Seite neu aufbauen */
ui_bereich_t ui_offen(void);
/* Seite zeigen und die bisherige löschen */
void ui_zeigen(lv_obj_t *seite);

lv_obj_t *ui_startseite(void);
lv_obj_t *ui_apps(void);
lv_obj_t *ui_mitteilungen(void);
lv_obj_t *ui_uhr(void);
lv_obj_t *ui_tools(void);
lv_obj_t *ui_einstellungen(void);
lv_obj_t *ui_schnellzugriff(void);
lv_obj_t *ui_kalender(void);
lv_obj_t *ui_aufgaben(void);
lv_obj_t *ui_notizen(void);
lv_obj_t *ui_rechner(void);
lv_obj_t *ui_musik(void);
lv_obj_t *ui_rekorder(void);
lv_obj_t *ui_dateien(void);
lv_obj_t *ui_fotos(void);
lv_obj_t *ui_terminal(void);
lv_obj_t *ui_pc(void);
void ui_pc_frage(void);     /* jede Sekunde: möchte ein neuer PC herein? */
lv_obj_t *ui_suche(void);
lv_obj_t *ui_ruhemodus(void);
void ui_flackertest(void); /* nur mit CONFIG_SATINOS_ENTWICKLUNG */
void ui_einstellungen_bereich(const char *name); /* welcher Bereich beim Öffnen gewählt ist */
/* Version und Fortschritt ab y, liefert das Ende. Der Takt meldet, wenn alles neu gebaut werden muss. */
int ui_updates_oben(lv_obj_t *feld, int y);
bool ui_updates_takt(void);
void ui_einrichten(bool an);   /* Ersteinrichtung, Schritt für Schritt auf der Seite der Einstellungen */

/* Was auf die Startseite passt. Die Nummern stehen in den Einstellungen, neue kommen ans Ende. */
extern const char *const UI_KARTEN_GROSS[], *const UI_KARTEN_KLEIN[];
#define UI_KARTEN_GROSS_ANZAHL 5
#define UI_KARTEN_KLEIN_ANZAHL 8
#define UI_RUHE_STILE 4
extern const char *const UI_RUHE_STIL[UI_RUHE_STILE];

/* ---- Licht, Ruhemodus, Sperre (ui_ruhemodus.c, ui_sperre.c) ---- */

int ui_helligkeit(void);
void ui_helligkeit_setzen(int prozent, bool speichern);
void ui_licht_takt(void);      /* Ruhemodus öffnen, abdunkeln, ausschalten */
void ui_licht_werte(void);     /* nach geänderten Einstellungen */
void ui_wecken(void);          /* Licht an, als hätte jemand getippt */
void ui_schlafen(void);
void ui_entsperrt(void);       /* zurück zur Seite vor dem Schlafen */

bool ui_gesperrt(void);
void ui_sperren(void);         /* nur, wenn eine PIN gesetzt ist */
lv_obj_t *ui_sperre(void);
void ui_pin_fragen(void (*danach)(void)); /* gleich weiter, wenn keine PIN gesetzt ist */
void ui_pin_waehlen(void);     /* neue PIN zweimal eingeben */

/* ---- Eingabe (ui_eingabe.c) ---- */

/* Bildschirmtastatur auf y 292 bis 584. taste bekommt das Zeichen, "\b" für Löschen und "\n" für die Taste rechts unten. */
typedef void (*ui_taste_cb_t)(const char *zeichen);
void ui_tastatur(lv_obj_t *seite, const char *letzte, ui_taste_cb_t taste);
/* Dieselbe mit flacheren Tasten, darüber bleibt von y 300 bis 346 Platz. Liefert die Tafel. */
lv_obj_t *ui_tastatur_terminal(lv_obj_t *seite, ui_taste_cb_t taste);
/* Text von außen, als hätte ihn jemand getippt. Ohne offene Tastatur passiert nichts. */
void ui_tastatur_text(const char *text);
void ui_tastatur_gross(bool an); /* nächster Buchstabe groß */

typedef struct {
    const char *titel, *hinweis, *vorgabe, *knopf;
    int mindestens, hoechstens; /* Zeichen, höchstens 128 */
    bool geheim;
    ui_bereich_t leiste;
    /* Bekommt den Text, bei Abbruch NULL. Danach zeigt es selbst eine Seite. */
    void (*fertig)(const char *text);
} ui_eingabe_t;
lv_obj_t *ui_eingabe(const ui_eingabe_t *e);

/* Rückfrage über allem. ja wird nur bei Zustimmung gerufen. */
void ui_frage(const char *titel, const char *text, const char *knopf, void (*ja)(void));
/* Kurzer Hinweis unten, verschwindet von selbst */
void ui_hinweis(const char *text);

/* ---- Hintergrunddienst (ui_dienst.c) ---- */

void ui_dienst_werte(void);    /* nach geänderten Einstellungen */
bool ui_zwischen(int von, int bis); /* ist es gerade zwischen diesen Stunden? */
bool ui_nachtruhe(void);       /* eingeschaltet und gerade in der Zeit */
bool ui_nicht_stoeren(void);   /* von Hand oder durch die Nachtruhe */

/* ---- Daten der Apps ---- */

typedef struct { uint8_t stunde, minute, tage, ton; bool an; } ui_wecker_t; /* tage: Bit 0 Montag, 0 heißt einmal */
#define UI_WECKER_MAX 12
void ui_uhr_laden(void);
void ui_uhr_takt(void);
/* Nächster Wecker als Text wie "Mo 06:30". false, wenn keiner gestellt ist. */
int ui_wecker_minuten(void); /* bis zum nächsten Wecker, -1 ohne */
bool ui_wecker_naechster(char *ziel, size_t platz);
int ui_timer_rest(void);       /* Sekunden, 0 wenn keiner läuft */
bool ui_wecker_klingelt(void);

void ui_kalender_laden(void);
/* Monatsblatt ohne Bedienung: Tage mit Termin haben einen Punkt */
void ui_monatsblatt(lv_obj_t *eltern, int x, int y, int w, int h);
void ui_kalender_takt(void);
/* Nächste Termine ab jetzt als Zeilen. Liefert die Anzahl. */
int ui_termine_naechste(ui_eintrag_t *ziel, int platz);

void ui_aufgaben_laden(void);
int ui_aufgaben_offen(ui_eintrag_t *ziel, int platz); /* liefert alle offenen, auch wenn weniger Platz ist */
void ui_aufgabe_erledigen(int offene_nr);

/* ---- Werkzeuge (ui_tools.c, ui_diagnose.c, ui_pins.c, ui_web.c) ---- */

typedef struct { const char *name, *was; const lv_image_dsc_t *icon; uint32_t farbe; void (*seite)(lv_obj_t *s); } ui_werkzeug_t;
void ui_werkzeug(const ui_werkzeug_t *w); /* NULL öffnet die Übersicht */
/* Füllen eine Seite, Leiste und Kopf sind schon da. ui_seite_fertig() rufen sie selbst. */
void ui_test_seite(lv_obj_t *s);
void ui_protokoll_seite(lv_obj_t *s);
void ui_pins_seite(lv_obj_t *s);
void ui_web_seite(lv_obj_t *s);
void ui_web_start(void);

/* ---- Terminal (ui_terminal.c, ui_server.c) ---- */

void ui_server_seite(lv_obj_t *s);      /* Auswahl, wohin */
void ui_server_verbinden(void);         /* noch einmal zum zuletzt gewählten Ziel */
void ui_befehle(void);                  /* gespeicherte Befehle zum Antippen */

/* ---- Fotos (ui_fotos.c) ---- */

void ui_foto_oeffnen(bool sd, const char *pfad); /* Vollbild, zurück geht es zur offenen Seite. pfad ab der Wurzel, mit / am Anfang */
/* Zeigt Bilder des zuletzt gewählten Ordners, eins nach dem anderen. false, wenn es keine gibt. */
bool ui_foto_rahmen(lv_obj_t *seite, lv_obj_t *eltern, int x, int y, int w, int h, int radius);

/* ---- Suche (ui_suche.c). Jeder Bereich liefert seine Einträge und öffnet sie. ---- */

void ui_suchknopf(lv_obj_t *seite);     /* Lupe im Kopf */
typedef struct { const char *name, *bereich, *auch; } ui_einstellung_t; /* auch: andere Wörter dafür */
const ui_einstellung_t *ui_einstellung(int i); /* NULL nach der letzten */
void ui_einstellung_oeffnen(int i);
const ui_werkzeug_t *ui_werkzeug_nr(int i);
bool ui_termin(int i, ui_eintrag_t *ziel);
void ui_termin_oeffnen(int i);
bool ui_aufgabe(int i, ui_eintrag_t *ziel);
int ui_notizen_letzte(ui_eintrag_t *ziel, int *nummern, int platz);
void ui_text_bearbeiten(const char *pfad); /* kleine Textdatei, danach geht es zu den Dateien */
void ui_notiz_oeffnen(int nummer);      /* die des Dateinamens */
void ui_server_waehlen(int i);
void ui_datei_oeffnen(bool sd, const char *pfad, bool ordner); /* pfad ab der Wurzel, mit / am Anfang */
