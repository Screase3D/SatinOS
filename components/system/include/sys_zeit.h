#pragma once

#include <stdbool.h>

/* Zeitzone setzen. Danach stimmt localtime_r(), sobald die Uhr gestellt ist. */
void sys_zeit_start(void);
/* Uhr über das Netz stellen und aktuell halten. Mehrfach aufrufen schadet nicht. */
void sys_zeit_holen(void);

#define SYS_ZONEN 12
extern const char *const SYS_ZONEN_NAMEN[SYS_ZONEN];
int sys_zone(void);
void sys_zone_setzen(int zone);
/* Ob die Uhrzeit aus dem Internet kommt, steht im Wert zeit_auto */
void sys_zeit_auto(bool an);
void sys_zeit_stellen(int jahr, int monat, int tag, int stunde, int minute);
/* Weltuhr: Ortszeit in einer anderen Zone. Rechnet kurz mit umgestellter Zone, nur aus der Oberfläche aufrufen. */
struct tm;
void sys_zeit_in(int zone, struct tm *ziel);
