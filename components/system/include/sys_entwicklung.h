#pragma once

/* Nimmt über UART0 Befehle an: F = Bildschirmfoto als JPEG, M = Messwerte,
 * V = Bild zehnmal ganz neu zeichnen und messen,
 * D = Displayverbindung drei Sekunden lang messen, L und drei Ziffern = Licht auf so viel Prozent,
 * P und acht Ziffern = auf x (vier Ziffern), y (vier Ziffern) tippen,
 * W = WLAN-Suche anstoßen und Zustand zeigen,
 * T und zehn Ziffern = Uhr auf diese Unixzeit stellen.
 * Ohne CONFIG_SATINOS_ENTWICKLUNG ohne Wirkung. */
void sys_entwicklung_start(void);
