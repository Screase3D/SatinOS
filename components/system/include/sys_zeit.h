#pragma once

/* Zeitzone setzen. Danach stimmt localtime_r(), sobald die Uhr gestellt ist. */
void sys_zeit_start(void);
/* Uhr über das Netz stellen und aktuell halten. Mehrfach aufrufen schadet nicht. */
void sys_zeit_holen(void);
