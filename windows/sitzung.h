// Hält die Verbindung zum Display, schickt Messwerte und auf Wunsch den Bildschirm. Läuft in eigenen Threads.
#pragma once
#include <string>

enum class Lauf { SUCHT, VERBUNDEN, KOPPELT };
struct Zustand {
    Lauf lauf = Lauf::SUCHT;
    bool usb = false;
    std::wstring version;       // des Displays
    std::wstring hinweis;       // was nicht klappt, sonst leer
    std::wstring zahl;          // beim Koppeln
    bool bestaetigt = false;    // hier schon, am Display noch nicht
    bool sendet = false;        // der Bildschirm wird gerade übertragen
    std::wstring monitor;
    int bilder = 0, kbyte = 0;  // je Sekunde
    bool langsame_aufnahme = false;
    bool steuern = false;       // das Display darf diesen PC bedienen
    bool netz_an = false, gekoppelt = false;
    std::wstring adresse;
};

void sitzung_start(void (*geaendert)()); // geaendert kommt aus einem beliebigen Thread
void sitzung_stopp();
Zustand sitzung_stand();
void sitzung_netz(bool an);
void sitzung_koppeln(const std::wstring &adresse); // leer: im Netz suchen
void sitzung_antwort(bool ja);                     // stimmt die Zahl?
void sitzung_vergessen();
void sitzung_steuern(bool an);
void sitzung_monitore();                           // Monitor dazu, weg oder anders
