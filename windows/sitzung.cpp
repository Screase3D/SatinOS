#include "weg.h"

#include "sitzung.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <timeapi.h>

#include "aufnahme.h"
#include "jpeg.h"
#include "steuern.h"
#include "text.h"
#include "version.h"
#include "werte.h"

enum { HALLO = 1, BILD, WERTE, LEBT, TON };
enum { ICH = 1, GEZEIGT, WUNSCH, LEBE, FINGER, BEFEHL };
constexpr size_t BILD_HOECHSTENS = 400 * 1024; // am Display ist Platz für 512 KB
constexpr const wchar_t *ORT = L"Software\\SatinOS";

static ULONGLONG ms() { return GetTickCount64(); }
static double genau()
{
    static const double takt = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000.0 / double(f.QuadPart); }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return double(t.QuadPart) * takt;
}

// ---- Stand für das Fenster ----

static std::mutex s_m;
static Zustand s_z;
static void (*s_geaendert)();
static std::atomic<bool> s_ende{ false }, s_steuern{ false };
static HANDLE s_wecker; // es gibt etwas zu tun

template <class F> static void stand(F aendern)
{
    {
        std::lock_guard l(s_m);
        aendern(s_z);
    }
    if (s_geaendert) s_geaendert();
}
Zustand sitzung_stand()
{
    std::lock_guard l(s_m);
    return s_z;
}

// ---- Gemerktes ----

static Partner s_partner; // nur der Arbeiter
static std::wstring s_koppeln;
static std::atomic<bool> s_will_koppeln{ false }, s_will_vergessen{ false };
static std::atomic<int> s_antwort{ 0 };

static void schreiben(const wchar_t *name, DWORD art, const void *d, size_t n) { RegSetKeyValueW(HKEY_CURRENT_USER, ORT, name, art, d, DWORD(n)); }
static void text_schreiben(const wchar_t *name, const std::wstring &t) { schreiben(name, REG_SZ, t.c_str(), (t.size() + 1) * 2); }

static void laden()
{
    DWORD an = 0, n = sizeof an;
    wchar_t t[256] = L"";
    uint8_t b[1024];
    RegGetValueW(HKEY_CURRENT_USER, ORT, L"WLAN", RRF_RT_REG_DWORD, nullptr, &an, &n);
    DWORD st = 0;
    n = sizeof st;
    RegGetValueW(HKEY_CURRENT_USER, ORT, L"Steuern", RRF_RT_REG_DWORD, nullptr, &st, &n);
    s_z.steuern = s_steuern = st != 0;
    n = sizeof t;
    RegGetValueW(HKEY_CURRENT_USER, ORT, L"Adresse", RRF_RT_REG_SZ, nullptr, t, &n);
    s_z.netz_an = an;
    s_z.adresse = t;
    n = sizeof b;
    if (RegGetValueW(HKEY_CURRENT_USER, ORT, L"Kopplung", RRF_RT_REG_BINARY, nullptr, b, &n)) return;
    std::vector<uint8_t> p = entschuetzen({ b, b + n });
    if (p.size() != sizeof s_partner) return;
    memcpy(&s_partner, p.data(), sizeof s_partner);
    SecureZeroMemory(p.data(), p.size());
    s_z.gekoppelt = true;
}

static void merken(const std::wstring &adresse)
{
    const auto *p = reinterpret_cast<const uint8_t *>(&s_partner);
    const std::vector<uint8_t> z = schuetzen({ p, p + sizeof s_partner });
    if (!z.empty()) schreiben(L"Kopplung", REG_BINARY, z.data(), z.size());
    text_schreiben(L"Adresse", adresse);
}

// ---- Eine Verbindung ----

class Sitzung {
public:
    explicit Sitzung(std::unique_ptr<Weg> w) : weg(std::move(w)) {}
    // Kehrt zurück, wenn die Verbindung weg ist oder abbrechen() es will
    template <class F> void laufen(F abbrechen)
    {
        zuletzt = ms();
        std::thread leser([this] { lesen(); });
        std::thread messer([this] { messen(); });
        hallo();
        steuerung_stellen();
        ULONGLONG geprueft = ms();
        while (!vorbei) {
            if (!bild_schicken()) WaitForSingleObject(neu, 100);
            if (ms() - geprueft < 500) continue;
            geprueft = ms();
            const ULONGLONG da = zuletzt; // zuerst lesen, der andere Thread stellt weiter vor
            if (ms() > da + 5000 || abbrechen()) vorbei = true;
            if (monitore_neu.exchange(false)) hallo(), steuerung_stellen();
        }
        weg->schliessen();
        SetEvent(neu);
        leser.join();
        messer.join();
        steuerung.reset();
        stand([](Zustand &z) { z.sendet = false, z.bilder = z.kbyte = 0; });
    }
    ~Sitzung() { CloseHandle(neu); }
    std::atomic<bool> monitore_neu{ false };
private:
    std::unique_ptr<Weg> weg;
    std::mutex m_senden, m;
    std::atomic<bool> vorbei{ false };
    std::atomic<ULONGLONG> zuletzt{ 0 };
    HANDLE neu = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    struct Wunsch { bool bild = false; int monitor = 0, lage = 0, bilder = 30, guete = 0; } wunsch; // unter m
    struct Unterwegs { uint32_t nr; double seit; bool scharf; };
    Abbildung lage;                                                                                 // unter m, des letzten Bildes
    std::deque<Unterwegs> unterwegs;                                                                // unter m
    double dauer_scharf = 0;                                                                        // dasselbe für Bilder in voller Güte
    double dauer = 0;                                                                               // ms von der Leitung bis zur Quittung, geglättet
    double frueher = 0;                                                                             // letzte Quittung

    void block(int art, const void *d, size_t n, std::vector<uint8_t> *fertig = nullptr)
    {
        std::vector<uint8_t> eigen, &b = fertig ? *fertig : eigen; // fertig: die ersten 8 Byte sind für den Kopf frei
        if (!fertig) {
            b.resize(8 + n);
            if (n) memcpy(&b[8], d, n);
        }
        const uint32_t l = uint32_t(b.size() - 8);
        const uint8_t k[8] = { 'S', 'P', 1, uint8_t(art), uint8_t(l), uint8_t(l >> 8), uint8_t(l >> 16), uint8_t(l >> 24) };
        memcpy(b.data(), k, 8);
        std::lock_guard g(m_senden);
        if (!vorbei && !weg->senden(b.data(), b.size())) vorbei = true;
    }

    // ---- Das Display steuert den PC ----

    std::mutex m_steuerung;
    std::unique_ptr<Steuerung> steuerung; // unter m_steuerung, nur da, wenn es erlaubt ist
    bool verschluckt = false;             // der Finger wurde im schwarzen Rand aufgelegt

    void steuerung_stellen()
    {
        std::lock_guard l(m_steuerung);
        if (!s_steuern) steuerung.reset();
        else if (!steuerung) steuerung = std::make_unique<Steuerung>([this](const std::string &t) { block(TON, t.data(), t.size()); });
        else steuerung->ton_melden();
    }
    void finger(const uint8_t *b)
    {
        std::lock_guard l(m_steuerung);
        if (!steuerung || !s_steuern) return;
        const int was = b[0] & 15;
        POINT p;
        bool drauf;
        {
            std::lock_guard g(m);
            drauf = lage.punkt(b[1] | b[2] << 8, b[3] | b[4] << 8, p);
        }
        aufnahme.festhalten(was != Steuerung::HOCH);
        if (was == Steuerung::RUNTER) verschluckt = !drauf;
        if (was <= Steuerung::BEWEGT && !verschluckt) steuerung->finger(was, b[0] >> 4 & 1, p);
    }

    std::vector<Monitor> liste;
    void hallo()
    {
        liste = monitore();
        wchar_t name[64] = L"";
        DWORD n = 64;
        GetComputerNameExW(ComputerNameDnsHostname, name, &n);
        std::string t = "name=" + gekappt(utf8(name), 32) + "\nprogramm=" VERSION "\nsteuern=" + (s_steuern ? "1" : "0") + "\n";
        for (size_t i = 0; i < liste.size() && i < 6; i++) t += "monitor=" + gekappt(utf8(liste[i].name), 39) + "\n";
        block(HALLO, t.data(), t.size());
        laeuft = -1;
    }

    void messen()
    {
        while (!vorbei) {
            const std::string t = werte_lesen();
            block(WERTE, t.data(), std::min<size_t>(t.size(), 1023));
            for (int i = 0; i < 10 && !vorbei; i++) Sleep(100);
        }
    }

    void bearbeiten(int art, const std::string &t)
    {
        zuletzt = ms();
        if (art == GEZEIGT && t.size() >= 6) {
            const auto *b = reinterpret_cast<const uint8_t *>(t.data());
            const uint32_t nr = b[0] | b[1] << 8 | b[2] << 16 | uint32_t(b[3]) << 24;
            std::lock_guard l(m);
            const double jetzt = genau();
            while (!unterwegs.empty() && int32_t(unterwegs.front().nr - nr) <= 0) {
                // War das vorige Bild noch unterwegs, zählt erst die Zeit ab dessen Ankunft
                // Wartete das Display auf seine Anzeige, hilft ein kleineres Bild nicht
                const double d = std::max(0.0, jetzt - std::max(unterwegs.front().seit, frueher) - (t.size() >= 8 ? b[6] | b[7] << 8 : 0));
                double &z = unterwegs.front().scharf ? dauer_scharf : dauer;
                z = z ? z * 0.8 + d * 0.2 : d;
                unterwegs.pop_front();
            }
            frueher = jetzt;
        } else if (art == FINGER && t.size() >= 5) {
            finger(reinterpret_cast<const uint8_t *>(t.data()));
            return;
        } else if (art == BEFEHL) {
            const size_t g = t.find('='), e = std::min(t.find('\n'), t.size());
            std::lock_guard l(m_steuerung);
            if (steuerung && s_steuern && g < e) steuerung->befehl(t.substr(0, g), t.substr(g + 1, e - g - 1));
            return;
        } else if (art == WUNSCH || art == ICH) {
            std::lock_guard l(m);
            std::wstring version;
            for (size_t a = 0; a < t.size();) {
                const size_t e = std::min(t.find('\n', a), t.size()), g = t.find('=', a);
                if (g < e) {
                    const std::string k = t.substr(a, g - a), w = t.substr(g + 1, e - g - 1);
                    const int z = atoi(w.c_str());
                    if (art == ICH && k == "version") version.assign(w.begin(), w.end());
                    if (art == WUNSCH && k == "bild") wunsch.bild = z;
                    if (art == WUNSCH && k == "monitor") wunsch.monitor = std::max(0, z);
                    if (art == WUNSCH && k == "lage") wunsch.lage = std::clamp(z, 0, 3);
                    if (art == WUNSCH && k == "bilder") wunsch.bilder = std::clamp(z, 1, 60);
                    if (art == WUNSCH && k == "guete") wunsch.guete = std::clamp(z, 0, 100);
                }
                a = e + 1;
            }
            if (art == ICH) stand([&](Zustand &z) { z.lauf = Lauf::VERBUNDEN, z.usb = weg->usb(), z.version = version, z.hinweis.clear(); });
        }
        SetEvent(neu);
    }

    void lesen()
    {
        std::vector<uint8_t> b(16384);
        std::string rest;
        while (!vorbei) {
            const int n = weg->lesen(b.data(), b.size());
            if (n <= 0) break;
            rest.append(reinterpret_cast<char *>(b.data()), size_t(n));
            while (rest.size() >= 8) {
                const auto *k = reinterpret_cast<const uint8_t *>(rest.data());
                const size_t l = size_t(k[4] | k[5] << 8 | k[6] << 16) | size_t(k[7]) << 24;
                if (k[0] != 'S' || k[1] != 'P' || k[2] != 1 || l > 4096) {
                    rest.clear();
                    vorbei = true; // neu anfangen
                    break;
                }
                if (rest.size() < 8 + l) break;
                bearbeiten(k[3], rest.substr(8, l));
                rest.erase(0, 8 + l);
            }
        }
        vorbei = true;
        SetEvent(neu);
    }

    // ---- Bild ----

    Aufnahme aufnahme;
    int laeuft = -1;             // dieser Monitor, -1: noch keiner
    uint32_t nr = 0;
    int guete = 75;              // folgt der Verbindung
    bool farbe = true;           // über USB auch in Bewegung die volle Farbauflösung, solange es schnell genug geht
    bool scharf = true;          // das letzte Bild war schon so gut wie möglich
    double letztes = 0, naechstes = 0, versucht = 0;
    int fehlversuche = 0;
    int zahl = 0;
    size_t bytes = 0;
    double sekunde = 0;
    bool takt = false;
    std::vector<uint8_t> jpeg, paket;

    void zaehlen()
    {
        const double t = genau();
        if (t - sekunde < 1000) return;
        const int b = int(zahl * 1000 / (t - sekunde) + 0.5), k = int(double(bytes) / (t - sekunde));
        const bool da = laeuft >= 0;
        const std::wstring name = da ? liste[size_t(laeuft)].name : L"";
        const bool lahm = da && !aufnahme.schnell();
        stand([&](Zustand &z) { z.sendet = da, z.bilder = b, z.kbyte = k, z.monitor = name, z.langsame_aufnahme = lahm; });
        zahl = 0;
        bytes = 0;
        sekunde = t;
    }

    // Weniger Güte gibt es nur in anhaltender Bewegung. Sonst pulsierte das ganze Bild zwischen unscharf und scharf, sobald sich
    // ab und zu etwas ändert, zum Beispiel eine Uhr. ds: so lange braucht ein Bild in voller Güte
    std::deque<double> neue; // wann in der letzten Sekunde neue Bilder kamen
    bool bewegt(double ds, double ziel)
    {
        const double t = genau();
        neue.push_back(t);
        while (t - neue.front() > 1000) neue.pop_front();
        if (aufnahme.anteil() > 0.15) return std::count_if(neue.begin(), neue.end(), [t](double x) { return t - x < 300; }) > 2;
        return neue.size() > 10 && ds > std::max(60.0, ziel * 1.2); // Mauszeiger, Tippen: scharf, solange die Verbindung mitkommt
    }

    // Lieber flüssig als scharf: Dauert ein Bild länger als sein Abstand zum nächsten, wird es kleiner
    void regeln(double d, double ziel, bool usb)
    {
        if (d > ziel * 1.05) {
            if (usb && farbe && guete <= 76) farbe = false;
            else guete = std::max(usb ? 50 : 30, guete - (d > ziel * 1.5 ? 6 : 2));
        } else if (d < ziel * 0.75) {
            if (guete < (usb ? 88 : 80)) guete++;
            else if (usb && !farbe && d < ziel * 0.5) farbe = true;
        }
    }

    // false: gerade nichts zu tun, auf neu warten
    bool bild_schicken()
    {
        Wunsch w;
        size_t offen;
        double d, ds;
        {
            std::lock_guard l(m);
            w = wunsch;
            offen = unterwegs.size();
            d = dauer;
            ds = dauer_scharf;
        }
        if (takt != w.bild) (takt = w.bild) ? timeBeginPeriod(1) : timeEndPeriod(1); // sonst wartet Windows in Schritten von 15 ms
        if (!w.bild || liste.empty()) {
            if (laeuft >= 0) {
                laeuft = -1;
                sekunde = 0;
                zaehlen();
            }
            return false;
        }
        const int m_ = std::min(w.monitor, int(liste.size()) - 1);
        if (laeuft != m_ || (!aufnahme.schnell() && genau() - versucht > (fehlversuche < 5 ? 3000 : 30000))) {
            // Nach der Windows-Abfrage für Rechte oder dem Sperrbildschirm klappt die schnelle Aufnahme erst beim nächsten Versuch
            fehlversuche = laeuft == m_ ? fehlversuche + 1 : 0;
            versucht = genau();
            aufnahme.start(liste[size_t(m_)]);
            laeuft = m_;
        }
        zaehlen();
        if (offen >= 2) {
            WaitForSingleObject(neu, 20);
            return true;
        }
        const double abstand = 1000.0 / w.bilder, t = genau();
        if (t < naechstes - 0.5) {
            Sleep(DWORD(std::clamp(naechstes - t, 1.0, 50.0)));
            return true;
        }
        const Aufnahme::Ergebnis e = aufnahme.holen(Lage(w.lage), 25);
        if (e == Aufnahme::NEU) {
            std::lock_guard l(m);
            lage = aufnahme.abbildung();
        }
        if (e == Aufnahme::FEHLER) {
            Sleep(200);
            versucht = genau();
            aufnahme.start(liste[size_t(laeuft)]);
            return true;
        }
        const bool usb = weg->usb(), stumm = e == Aufnahme::NICHTS;
        if (stumm && (scharf || !nr || genau() - letztes < 300)) return true;
        // Ruht das Bild, kommt es einmal in voller Güte hinterher
        const double ziel = std::max(usb ? 0.0 : 40.0, abstand);
        const bool fein = w.guete ? w.guete >= 70 : stumm || !bewegt(ds, ziel);
        if (!w.guete && !fein && d) regeln(d, ziel, usb);
        // Fester Takt: Kam das Bild etwas spät, folgt das nächste früher. Nach einer Pause beginnt er neu.
        const double jetzt = genau();
        naechstes = jetzt - naechstes > abstand ? jetzt + abstand : naechstes + abstand;
        const bool voll = fein || (!w.guete && usb && farbe);
        int q = w.guete ? w.guete : fein ? 88 : guete;
        for (;; q = q * 3 / 4) {
            jpeg_schreiben(aufnahme.bild(), BREIT, HOCH, BREIT * 4, q, voll, jpeg);
            if (jpeg.size() <= BILD_HOECHSTENS || q < 15) break;
        }
        if (jpeg.size() > BILD_HOECHSTENS) return true;
        scharf = stumm || fein || (voll && q >= 88); // besser wird es nicht, auch wenn es für die volle Güte zu groß war
        nr++;
        paket.assign(12, 0);
        for (int i = 0; i < 4; i++) paket[size_t(8 + i)] = uint8_t(nr >> i * 8);
        paket.insert(paket.end(), jpeg.begin(), jpeg.end());
        letztes = genau();
        {
            std::lock_guard l(m);
            unterwegs.push_back({ nr, letztes, fein });
        }
        zahl++;
        bytes += paket.size();
        block(BILD, nullptr, 0, &paket);
        return true;
    }
};

// ---- Der Arbeiter: sucht ein Display und bleibt daran ----

static std::atomic<Sitzung *> s_sitzung{ nullptr };
static std::thread s_arbeiter;

template <class F> static void bedienen(std::unique_ptr<Weg> w, F abbrechen)
{
    Sitzung s(std::move(w));
    {
        std::lock_guard l(s_m);
        s_sitzung = &s;
    }
    s.laufen([&] { return s_ende || s_will_koppeln || s_will_vergessen || abbrechen(); });
    std::lock_guard l(s_m);
    s_sitzung = nullptr;
}

static bool frage(const std::wstring &zahl, const std::function<bool()> &abgesagt)
{
    s_antwort = 0;
    stand([&](Zustand &z) { z.zahl = zahl, z.bestaetigt = false; });
    for (int i = 0; i < 600 && !s_antwort && !s_ende && !abgesagt(); i++) Sleep(100);
    stand([](Zustand &z) { z.bestaetigt = s_antwort == 1; });
    return s_antwort == 1;
}

static void koppeln()
{
    std::wstring adresse;
    {
        std::lock_guard l(s_m);
        adresse = s_koppeln;
    }
    stand([](Zustand &z) { z.lauf = Lauf::KOPPELT, z.zahl.clear(), z.hinweis.clear(); });
    if (adresse.empty()) {
        const auto v = netz_suchen();
        if (!v.empty()) adresse = v[0];
    }
    std::wstring hinweis;
    std::unique_ptr<Weg> w;
    Partner p;
    if (adresse.empty()) {
        hinweis = L"Kein Display im Netz gefunden. Am Display muss in der App PC die Verbindung über WLAN eingeschaltet sein. Die Adresse lässt sich auch von Hand eintragen.";
    } else {
        switch (netz_oeffnen(adresse, false, p, frage, w)) {
        case Netz::VERBUNDEN:
            s_partner = p;
            merken(adresse);
            sitzung_netz(true);
            stand([&](Zustand &z) { z.gekoppelt = true, z.adresse = adresse; });
            break;
        case Netz::ABGELEHNT: hinweis = L"Am Display wurde die Verbindung nicht erlaubt."; break;
        case Netz::ABGEBROCHEN: break;
        default: hinweis = L"Unter " + adresse + L" antwortet kein Display.";
        }
    }
    stand([&](Zustand &z) { z.lauf = Lauf::SUCHT, z.hinweis = hinweis, z.zahl.clear(); });
    if (!w) return;
    bedienen(std::move(w), [] { return usb_steckt(); });
    stand([](Zustand &z) { z.lauf = Lauf::SUCHT, z.version.clear(); });
}

static void arbeiten()
{
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    werte_start();
    ULONGLONG netz_zuletzt = 0;
    while (!s_ende) {
        if (s_will_vergessen.exchange(false)) {
            RegDeleteKeyValueW(HKEY_CURRENT_USER, ORT, L"Kopplung");
            SecureZeroMemory(&s_partner, sizeof s_partner);
            sitzung_netz(false);
            stand([](Zustand &z) { z.gekoppelt = false, z.hinweis.clear(); });
        }
        if (s_will_koppeln.exchange(false)) koppeln();
        std::wstring fehler;
        if (auto w = usb_oeffnen(fehler)) {
            bedienen(std::move(w), [] { return false; });
            stand([](Zustand &z) { z.lauf = Lauf::SUCHT, z.version.clear(); });
            continue;
        }
        const Zustand z = sitzung_stand();
        if (fehler.empty() && z.netz_an && z.gekoppelt && !z.adresse.empty() && (!netz_zuletzt || ms() - netz_zuletzt > 4000)) {
            std::unique_ptr<Weg> w;
            std::wstring adresse = z.adresse;
            Netz e = netz_oeffnen(adresse, true, s_partner, nullptr, w);
            if (e == Netz::NICHT_ERREICHBAR) { // hat das Display eine neue Adresse bekommen?
                for (const std::wstring &a : netz_suchen()) {
                    if (a == adresse) continue;
                    e = netz_oeffnen(a, true, s_partner, nullptr, w);
                    if (e != Netz::VERBUNDEN) continue;
                    text_schreiben(L"Adresse", a);
                    stand([&](Zustand &x) { x.adresse = a; });
                    break;
                }
            }
            if (w) {
                bedienen(std::move(w), [] { return usb_steckt() || !sitzung_stand().netz_an; });
                stand([](Zustand &x) { x.lauf = Lauf::SUCHT, x.version.clear(); });
                netz_zuletzt = 0;
                Sleep(300);
                continue;
            }
            netz_zuletzt = ms();
            if (e == Netz::UNBEKANNT) fehler = L"Das Display kennt diesen PC nicht mehr. Bitte neu koppeln.";
            if (fehler != sitzung_stand().hinweis) stand([&](Zustand &x) { x.hinweis = fehler; });
        } else if (!fehler.empty() && fehler != z.hinweis) {
            stand([&](Zustand &x) { x.hinweis = fehler; });
        }
        WaitForSingleObject(s_wecker, 1000);
    }
    WSACleanup();
}

void sitzung_start(void (*geaendert)())
{
    s_geaendert = geaendert;
    s_wecker = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    laden();
    s_arbeiter = std::thread(arbeiten);
}
void sitzung_stopp()
{
    s_ende = true;
    SetEvent(s_wecker);
    s_arbeiter.join();
}
void sitzung_netz(bool an)
{
    const DWORD w = an;
    schreiben(L"WLAN", REG_DWORD, &w, sizeof w);
    stand([&](Zustand &z) { z.netz_an = an; });
    SetEvent(s_wecker);
}
void sitzung_koppeln(const std::wstring &adresse)
{
    {
        std::lock_guard l(s_m);
        s_koppeln = adresse;
    }
    s_will_koppeln = true;
    SetEvent(s_wecker);
}
void sitzung_antwort(bool ja) { s_antwort = ja ? 1 : 2; }
void sitzung_vergessen()
{
    s_will_vergessen = true;
    SetEvent(s_wecker);
}
void sitzung_steuern(bool an)
{
    const DWORD w = an;
    schreiben(L"Steuern", REG_DWORD, &w, sizeof w);
    s_steuern = an;
    stand([&](Zustand &z) { z.steuern = an; });
    sitzung_monitore();
}
void sitzung_monitore()
{
    std::lock_guard l(s_m);
    if (Sitzung *s = s_sitzung) s->monitore_neu = true;
}
