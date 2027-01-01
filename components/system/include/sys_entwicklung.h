#pragma once

/* Nimmt über UART0 Befehle an: F = Bildschirmfoto als JPEG, M = Messwerte,
 * V = Bild zehnmal ganz neu zeichnen und messen,
 * T und zehn Ziffern = Uhr auf diese Unixzeit stellen.
 * Ohne CONFIG_SATINOS_ENTWICKLUNG ohne Wirkung. */
void sys_entwicklung_start(void);
