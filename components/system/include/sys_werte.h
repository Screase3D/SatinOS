/* Kleine Einstellungen, die einen Neustart überleben. Schlüssel höchstens 15 Zeichen. */
#pragma once

#include <stddef.h>

int sys_wert(const char *schluessel, int standard);
void sys_wert_setzen(const char *schluessel, int wert);
void sys_wert_text(const char *schluessel, char *ziel, size_t platz); /* leer, wenn es ihn nicht gibt */
void sys_wert_text_setzen(const char *schluessel, const char *text);
