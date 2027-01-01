/* Bausteine, die sich alle Bildschirme teilen. Maße in Bildschirm-Pixeln wie in design/prototype. */
#pragma once

#include "esp_err.h"
#include "lvgl.h"
#include "ui_assets.h"
#include "ui_farben.h"

/* Lädt die Vorlagen ins PSRAM: scharf und als Glas (weich, mit Füllung) */
esp_err_t ui_hintergrund_laden(void);

/* Seite aufbauen: beginnen, Flächen anlegen, fertig. Glas und Schatten landen im Hintergrundbild der Seite. Das Bild wird
 * beim ersten Mal gerechnet und danach wiederverwendet, Glas muss also bei jedem Aufbau an derselben Stelle liegen. */
typedef enum { UI_BILD_START, UI_BILD_EINSTELLUNGEN, UI_BILD_UPDATES, UI_BILD_EINGABE, UI_BILD_RUHEMODUS,
               UI_BILDER } ui_bild_t;
lv_obj_t *ui_seite_beginnen(ui_bild_t bild);
void ui_seite_glas(int x, int y, int w, int h, int radius);
/* Wie box-shadow in CSS */
void ui_seite_schatten(int x, int y, int w, int h, int radius, int versatz_y, int weite, uint32_t farbe, int deckkraft);
void ui_seite_fertig(lv_obj_t *seite);

/* Glasfläche an absoluter Position. Sie steht fest, weil sie im Hintergrundbild steckt. */
lv_obj_t *ui_glas(lv_obj_t *seite, int x, int y, int w, int h, int radius);
/* Kind an absolute Bildschirmposition setzen. Ein Rand des Elternobjekts muss vorher gesetzt sein. */
void ui_setzen(lv_obj_t *o, int x, int y);

lv_obj_t *ui_flaeche(lv_obj_t *eltern, int x, int y, int w, int h, uint32_t farbe, lv_opa_t deckkraft, int radius);
/* Text, dessen Zeile bei mitte_y zentriert ist. x ist absolut. */
lv_obj_t *ui_text(lv_obj_t *eltern, int x, int mitte_y, const lv_font_t *schrift, uint32_t farbe, const char *text);
lv_obj_t *ui_icon(lv_obj_t *eltern, int mitte_x, int mitte_y, const lv_image_dsc_t *icon, uint32_t farbe);
/* Gefüllter Knopf mit Leuchten */
lv_obj_t *ui_akzentknopf(lv_obj_t *eltern, int x, int y, int groesse, int radius, uint32_t farbe, int leuchten,
                         lv_opa_t leucht_deckkraft, const lv_image_dsc_t *icon);

/* Text mit fester Breite, rechtsbündig. Zu langer Text endet mit Punkten. */
lv_obj_t *ui_text_rechts(lv_obj_t *eltern, int x, int w, int mitte_y, const lv_font_t *schrift, uint32_t farbe,
                         const char *text);
/* Runder Knopf aus Glas mit Text. farbe 0 heißt Glas, sonst gefüllt mit dunkler Schrift. Liefert den Knopf. */
lv_obj_t *ui_knopf(lv_obj_t *eltern, int x, int y, int w, int h, uint32_t farbe, const lv_font_t *schrift,
                   const char *text, lv_event_cb_t tipp, void *daten);
void ui_knopf_text(lv_obj_t *knopf, const char *text);
/* Schalter 70 x 44. Meldet LV_EVENT_VALUE_CHANGED, der Zustand steht in LV_STATE_CHECKED. */
lv_obj_t *ui_schalter(lv_obj_t *eltern, int x, int mitte_y, bool an, lv_event_cb_t geaendert, void *daten);
void ui_schalter_stellen(lv_obj_t *schalter, bool an);
/* Gleich breite Felder nebeneinander, Höhe 52. gewaehlt bekommt den Index als lv_event_get_param(). */
lv_obj_t *ui_auswahl(lv_obj_t *eltern, int x, int y, int w, const char *const *namen, int anzahl, int aktiv,
                     lv_event_cb_t gewaehlt);
/* Dasselbe für die Zeilen der Einstellungen: Breite nach dem Text, Höhe 50, endet bei rechts */
lv_obj_t *ui_auswahl_rechts(lv_obj_t *eltern, int rechts, int mitte_y, const char *const *namen, int anzahl, int aktiv,
                            lv_event_cb_t gewaehlt);
void ui_bei_tipp(lv_obj_t *o, lv_event_cb_t tipp, void *daten);

typedef struct {
    int stand;      /* ändert sich jede Minute, 0 solange die Uhr nicht gestellt ist */
    char uhr[24];   /* dann nur Striche */
    char datum[40];
} ui_zeit_t;
void ui_zeit(ui_zeit_t *ziel);

typedef enum { UI_BEREICH_START, UI_BEREICH_BILDSCHIRM, UI_BEREICH_GAMING, UI_BEREICH_TOOLS, UI_BEREICH_DASHBOARD,
               UI_BEREICH_EINSTELLUNGEN, UI_BEREICH_SCHNELLZUGRIFF, UI_BEREICHE,
               UI_BEREICH_RUHEMODUS /* ohne Knopf in der Leiste */ } ui_bereich_t;
void ui_leiste(lv_obj_t *seite, ui_bereich_t aktiv);
/* Bereich öffnen. Noch nicht gebaute Bereiche werden nur protokolliert. */
void ui_oeffnen(ui_bereich_t bereich);

/* Seite zeigen und die bisherige löschen */
void ui_zeigen(lv_obj_t *seite);

lv_obj_t *ui_startseite(void);
lv_obj_t *ui_einstellungen(void);
lv_obj_t *ui_updates(void);
lv_obj_t *ui_ruhemodus(void);
/* Ruhemodus öffnen, wenn so viele Minuten niemand tippt. 0 heißt nie. */
void ui_ruhe_start(void);
int ui_ruhe_nach(void);
void ui_ruhe_nach_setzen(int minuten);
void ui_flackertest(void); /* nur mit CONFIG_SATINOS_ENTWICKLUNG */
/* Kopf der Einstellungen mit Titel und Umschalter Alle / Updates */
void ui_einstellungen_kopf(lv_obj_t *seite, const char *titel, int aktiv);
/* Texteingabe mit Bildschirmtastatur. fertig bekommt den Text, bei Abbruch NULL. Danach zeigt es selbst eine Seite. */
typedef void (*ui_eingabe_cb_t)(const char *text);
lv_obj_t *ui_eingabe(const char *titel, const char *hinweis, int mindestens, int hoechstens, const char *knopf,
                     ui_eingabe_cb_t fertig);
