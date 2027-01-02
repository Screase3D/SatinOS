// Ein Monitor als Bild in Displaygröße, 1024 x 600 zu 4 Byte (B, G, R, egal), oben beginnend
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>
#include <windows.h>

constexpr int BREIT = 1024, HOCH = 600;
enum Lage { EINPASSEN, FUELLEN, STRECKEN, ORIGINAL }; // ORIGINAL: Punkt für Punkt, der Ausschnitt folgt dem Mauszeiger

struct Monitor { HMONITOR h; RECT r; std::wstring name; }; // name wie "Dell U2723QE, 2560 x 1440"
std::vector<Monitor> monitore();

// Wohin der Monitor im Bild fällt
struct Abbildung {
    RECT monitor = {}, bild = {};
    bool punkt(int x, int y, POINT &p) const; // welcher Punkt des Schirms hier zu sehen ist. false: keiner, schwarzer Rand
};

class Aufnahme {
public:
    Aufnahme();
    ~Aufnahme();
    bool start(const Monitor &m, bool nur_gdi = false); // bereitet auch nach einem Fehler neu vor
    enum Ergebnis { NICHTS, NEU, FEHLER };
    Ergebnis holen(Lage lage, int warten_ms); // NICHTS: seit dem letzten Mal hat sich nichts geändert
    const uint8_t *bild() const { return punkte; }
    Abbildung abbildung() const { return { m.r, ziel(letzte) }; }          // des zuletzt geholten Bildes
    void festhalten(bool an) { fest = an; } // solange ein Finger liegt, bleibt der Ausschnitt stehen. Aus jedem Thread
    double anteil() const { return geaendert; } // des Bildes, der sich gegenüber dem vorigen geändert hat, 0 bis 1
    bool schnell() const { return d != nullptr; }
    static bool selbsttest(std::string &bericht);
private:
    struct D3D;
    D3D *d = nullptr;
    Monitor m = {};
    HDC dc = nullptr;
    HBITMAP dib = nullptr;
    uint8_t *punkte = nullptr;
    std::vector<uint8_t> vorher;
    Lage letzte = EINPASSEN;
    std::atomic<bool> fest{ false };
    POINT ecke = {}, maus = { -1, -1 }; // des Ausschnitts im Monitor
    bool nachfuehren();
    bool erstes = true;
    double geaendert = 1;
    bool vergleichen();
    RECT ziel(Lage lage) const; // wohin der ganze Monitor im Bild fällt, darf darüber hinausragen
    bool d3d_start();
    Ergebnis d3d_holen(Lage lage, int warten_ms);
    Ergebnis gdi_holen(Lage lage);
    void zeiger(Lage lage);
};
