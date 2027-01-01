/* Gerätetest: prüft die Hardware und merkt sich die Ergebnisse bis zum Neustart */
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    SYS_TEST_PSRAM, SYS_TEST_INTERN, SYS_TEST_SD, SYS_TEST_TOUCH, SYS_TEST_FUEHLER, SYS_TEST_WLAN, SYS_TEST_INTERNET, /* laufen von selbst */
    SYS_TEST_BILD, SYS_TEST_FINGER, SYS_TEST_TON, SYS_TEST_MIKRO, /* beurteilt der Nutzer */
    SYS_TESTS
} sys_test_t;
#define SYS_TESTS_VON_SELBST SYS_TEST_BILD
typedef enum { SYS_TEST_OFFEN, SYS_TEST_LAEUFT, SYS_TEST_GUT, SYS_TEST_SCHLECHT, SYS_TEST_FEHLT } sys_test_zustand_t;
typedef struct { sys_test_zustand_t zustand; char text[72]; } sys_test_stand_t;

extern const char *const SYS_TEST_NAMEN[SYS_TESTS];
void sys_test_start(void); /* alle, die von selbst laufen, im Hintergrund */
bool sys_test_laeuft(void);
void sys_test_stand(sys_test_stand_t ziel[SYS_TESTS]);
void sys_test_eintragen(sys_test_t welcher, sys_test_zustand_t zustand, const char *text);
int sys_test_text(char *ziel, size_t platz); /* eine Zeile je Test. Liefert die Länge. */
