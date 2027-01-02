// Ein weiterer Monitor, den es nur auf dem Display gibt. Den Monitor stellt der freie "Virtual Display Driver", SatinOS
// richtet ihn nur ein. https://github.com/VirtualDrivers/Virtual-Display-Driver
#pragma once
#include <string>

constexpr const wchar_t *ZUSATZ_TREIBER = L"Virtual Display Driver";
constexpr const wchar_t *ZUSATZ_SEITE = L"https://github.com/VirtualDrivers/Virtual-Display-Driver/releases";

struct Zusatz {
    bool treiber = false, an = false, passt = false; // installiert, als Monitor eingeschaltet, 1024 x 600
    int breit = 0, hoch = 0;
};
Zusatz zusatz_stand();
// Dauert einige Sekunden. Fragt nach Administratorrechten, wenn der Treiber die Auflösung noch nicht kennt. Leer: geklappt
std::wstring zusatz_einschalten();
std::wstring zusatz_ausschalten();
// Der Teil mit Administratorrechten, SatinOS.exe --zusatz. 0: geklappt
int zusatz_einrichten();
// 1024 x 600 in die Einstellungen des Treibers eintragen. false: nicht verstanden, xml bleibt wie es war
bool zusatz_eintragen(std::string &xml);
