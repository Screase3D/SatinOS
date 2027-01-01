#pragma once

/* Zeitzone setzen. Danach stimmt localtime_r(), sobald die Uhr gestellt ist. */
void sys_zeit_start(void);
/* Uhr über das Netz stellen und aktuell halten. Mehrfach aufrufen schadet nicht. */
void sys_zeit_holen(void);

#define SYS_ZONEN 12
extern const char *const SYS_ZONEN_NAMEN[SYS_ZONEN];
int sys_zone(void);
void sys_zone_setzen(int zone);
/* Uhr von Hand stellen. Steht das Netz, überschreibt es den Wert beim nächsten Abgleich. */
void sys_zeit_stellen(int jahr, int monat, int tag, int stunde, int minute);
/* Weltuhr: Ortszeit in einer anderen Zone. Rechnet kurz mit umgestellter Zone, nur aus der Oberfläche aufrufen. */
struct tm;
void sys_zeit_in(int zone, struct tm *ziel);
