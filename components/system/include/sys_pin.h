/* PIN der Bildschirmsperre. Gespeichert ist nur ein Streuwert. Gegen jemanden, der den Flash ausliest, schützt das nicht:
 * Vier Ziffern sind schnell durchprobiert, und die Daten selbst liegen unverschlüsselt. */
#pragma once

#include <stdbool.h>

bool sys_pin_da(void);
bool sys_pin_stimmt(const char *pin);
void sys_pin_setzen(const char *pin); /* NULL entfernt sie */
