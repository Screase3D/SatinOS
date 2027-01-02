// Die beiden Wege zum Display. Was darüber läuft, steht in sitzung.cpp und docs/PC-PROTOKOLL.md.
#pragma once
#include <winsock2.h> // vor windows.h
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "krypto.h"

class Weg {
public:
    virtual ~Weg() = default;
    virtual bool senden(const uint8_t *d, size_t n) = 0;  // ein ganzer Block
    virtual int lesen(uint8_t *ziel, size_t platz) = 0;   // wartet, 0 oder weniger: vorbei
    virtual void schliessen() = 0;                        // weckt senden() und lesen() in anderen Threads
    virtual bool usb() const = 0;
};

// Steckt ein Display? Dann ist die Verbindung frisch aufgesetzt. fehler bleibt leer, wenn keins da ist.
std::unique_ptr<Weg> usb_oeffnen(std::wstring &fehler);
bool usb_steckt();

struct Partner { uint8_t id[8]; Wert32 schluessel; }; // aus der Kopplung
enum class Netz { VERBUNDEN, NICHT_ERREICHBAR, UNBEKANNT, ABGELEHNT, ABGEBROCHEN };
// Mit gekoppelt == false wird neu gekoppelt: frage zeigt die Zahl und liefert, ob sie stimmt, partner wird gefüllt.
// Kommt vom Display die Absage, während frage läuft, liefert abgesagt() true.
using Frage = std::function<bool(const std::wstring &zahl, const std::function<bool()> &abgesagt)>;
Netz netz_oeffnen(const std::wstring &adresse, bool gekoppelt, Partner &partner, const Frage &frage, std::unique_ptr<Weg> &ziel);
std::vector<std::wstring> netz_suchen(); // Adressen, dauert etwa eine Sekunde
