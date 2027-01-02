// Ein Monitor als Bild in Displaygröße, 1024 x 600 zu 4 Byte (B, G, R, egal), oben beginnend
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <windows.h>

constexpr int BREIT = 1024, HOCH = 600;
enum Lage { EINPASSEN, FUELLEN, STRECKEN };

struct Monitor { HMONITOR h; RECT r; std::wstring name; }; // name wie "Dell U2723QE, 2560 x 1440"
std::vector<Monitor> monitore();

class Aufnahme {
public:
    Aufnahme();
    ~Aufnahme();
    bool start(const Monitor &m, bool nur_gdi = false); // bereitet auch nach einem Fehler neu vor
    enum Ergebnis { NICHTS, NEU, FEHLER };
    Ergebnis holen(Lage lage, int warten_ms); // NICHTS: seit dem letzten Mal hat sich nichts geändert
    const uint8_t *bild() const { return punkte; }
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
    bool erstes = true;
    RECT ziel(Lage lage) const; // wohin der ganze Monitor im Bild fällt, darf darüber hinausragen
    bool d3d_start();
    Ergebnis d3d_holen(Lage lage, int warten_ms);
    Ergebnis gdi_holen(Lage lage, int warten_ms);
    void zeiger(Lage lage);
};
