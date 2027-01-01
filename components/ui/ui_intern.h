/* Bausteine, die sich alle Bildschirme teilen. Maße in Bildschirm-Pixeln wie in design/prototype. */
#pragma once

#include "esp_err.h"
#include "lvgl.h"
#include "ui_assets.h"
#include "ui_farben.h"

/* Lädt die Vorlagen ins PSRAM: scharf und als Glas (weich, mit Füllung) */
esp_err_t ui_hintergrund_laden(void);

/* Seite aufbauen: beginnen, Flächen anlegen, fertig. Glas und Schatten landen im Hintergrundbild der Seite. */
void ui_seite_beginnen(void);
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

typedef enum { UI_BEREICH_START, UI_BEREICH_BILDSCHIRM, UI_BEREICH_GAMING, UI_BEREICH_TOOLS, UI_BEREICH_DASHBOARD,
               UI_BEREICH_EINSTELLUNGEN, UI_BEREICH_SCHNELLZUGRIFF, UI_BEREICHE } ui_bereich_t;
void ui_leiste(lv_obj_t *seite, ui_bereich_t aktiv);
/* Bereich öffnen. Noch nicht gebaute Bereiche werden nur protokolliert. */
void ui_oeffnen(ui_bereich_t bereich);

lv_obj_t *ui_startseite(void);
