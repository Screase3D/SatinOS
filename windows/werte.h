// Auslastung, Takt, Temperatur und Ähnliches. Alles kommt aus Windows selbst, ohne Treiber und ohne Rechte.
#pragma once
#include <string>

void werte_start();
// Als Zeilen "name=zahl" für docs/PC-PROTOKOLL.md. Was es auf diesem PC nicht gibt, fehlt.
std::string werte_lesen();
