// JPEG-Encoder für den Hardware-Decoder des ESP32-P4. Ohne Windows-Abhängigkeit, wird auch unter Linux geprüft (pruefen/jpeg.cpp).
#pragma once
#include <cstdint>
#include <vector>

// Ein Bild, 4 Byte je Punkt in der Reihenfolge B, G, R, egal. Helligkeit und Farbe kommen wie beim Fernsehen in den Bereich
// 16 bis 235 und 16 bis 240, so erwartet es der Decoder. Bei volle_farbe behält jeder Punkt seine eigene Farbe, sonst teilen
// sich je vier eine: kleiner, aber farbige Schrift wird unscharf.
void jpeg_schreiben(const uint8_t *bgrx, int breit, int hoch, int zeile, int guete, bool volle_farbe, std::vector<uint8_t> &ziel);
