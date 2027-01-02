#include "weg.h"

#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <initguid.h>
#include <setupapi.h>
#include <winusb.h>
#include <algorithm>
#include <cstring>
#include <mutex>

#include "text.h"

// ---- USB ----

DEFINE_GUID(DISPLAY, 0x56DF319C, 0x8E43, 0x4A7B, 0x91, 0xD0, 0x2B, 0x6C, 0x7E, 0x0A, 0x5F, 0x41); // wie in sys_pc_usb.c
constexpr UCHAR RAUS = 0x01, REIN = 0x81, BITTE_NEU = 0x21;

static std::wstring usb_pfad()
{
    std::wstring z;
    const HDEVINFO liste = SetupDiGetClassDevsW(&DISPLAY, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (liste == INVALID_HANDLE_VALUE) return z;
    SP_DEVICE_INTERFACE_DATA i = {};
    i.cbSize = sizeof i;
    if (SetupDiEnumDeviceInterfaces(liste, nullptr, &DISPLAY, 0, &i)) {
        DWORD n = 0;
        SetupDiGetDeviceInterfaceDetailW(liste, &i, nullptr, 0, &n, nullptr);
        std::vector<uint8_t> b(n + sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W));
        auto *d = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(b.data());
        d->cbSize = sizeof *d;
        if (SetupDiGetDeviceInterfaceDetailW(liste, &i, d, n, nullptr, nullptr)) z = d->DevicePath;
    }
    SetupDiDestroyDeviceInfoList(liste);
    return z;
}

bool usb_steckt() { return !usb_pfad().empty(); }

class Usb : public Weg {
public:
    HANDLE datei = INVALID_HANDLE_VALUE;
    WINUSB_INTERFACE_HANDLE h = nullptr;
    ~Usb() override
    {
        if (h) WinUsb_Free(h);
        if (datei != INVALID_HANDLE_VALUE) CloseHandle(datei);
    }
    bool start()
    {
        UCHAR an = TRUE;
        ULONG zeit = 4000; // das Display macht auch mal eine Sekunde Pause, wenn es gerade ein Bild freiräumt
        WinUsb_SetPipePolicy(h, RAUS, SHORT_PACKET_TERMINATE, sizeof an, &an);
        WinUsb_SetPipePolicy(h, RAUS, PIPE_TRANSFER_TIMEOUT, sizeof zeit, &zeit);
        // Hat ein früheres Programm mitten in einer Übertragung aufgehört, wartet das Display noch auf deren Rest. Ein kurzer
        // Block beendet sie, die Bitte danach lässt alles Bisherige verfallen.
        const uint8_t leer[8] = { 'S', 'P', 1, 4 };
        if (!senden(leer, sizeof leer)) return false;
        WINUSB_SETUP_PACKET p = { 0x41, BITTE_NEU, 0, 0, 0 };
        ULONG n;
        return WinUsb_ControlTransfer(h, p, nullptr, 0, &n, nullptr);
    }
    bool senden(const uint8_t *d, size_t n) override
    {
        ULONG r = 0;
        return !zu && WinUsb_WritePipe(h, RAUS, const_cast<PUCHAR>(d), ULONG(n), &r, nullptr) && r == n;
    }
    int lesen(uint8_t *z, size_t platz) override
    {
        ULONG n = 0;
        do {
            if (zu || !WinUsb_ReadPipe(h, REIN, z, ULONG(platz), &n, nullptr)) return -1;
        } while (!n);
        return int(n);
    }
    void schliessen() override
    {
        zu = true;
        WinUsb_AbortPipe(h, REIN);
        WinUsb_AbortPipe(h, RAUS);
    }
    bool usb() const override { return true; }
private:
    volatile bool zu = false;
};

std::unique_ptr<Weg> usb_oeffnen(std::wstring &fehler)
{
    fehler.clear();
    const std::wstring pfad = usb_pfad();
    if (pfad.empty()) return nullptr;
    auto u = std::make_unique<Usb>();
    u->datei = CreateFileW(pfad.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (u->datei == INVALID_HANDLE_VALUE) {
        fehler = GetLastError() == ERROR_ACCESS_DENIED ? L"Ein anderes Programm benutzt das Display schon." : L"Das Display antwortet am USB-Kabel nicht.";
        return nullptr;
    }
    if (!WinUsb_Initialize(u->datei, &u->h)) {
        fehler = L"Windows hat den USB-Treiber für das Display noch nicht geladen.";
        return nullptr;
    }
    if (!u->start()) {
        fehler = L"Das Display antwortet am USB-Kabel nicht.";
        return nullptr;
    }
    return u;
}

// ---- WLAN ----

constexpr int PORT = 5810;
constexpr size_t SATZ = 16384;

static bool alles_raus(SOCKET s, const uint8_t *d, size_t n)
{
    while (n) {
        const int k = send(s, reinterpret_cast<const char *>(d), int(n), 0);
        if (k <= 0) return false;
        d += k;
        n -= size_t(k);
    }
    return true;
}
static bool alles_rein(SOCKET s, uint8_t *z, size_t n)
{
    while (n) {
        const int k = recv(s, reinterpret_cast<char *>(z), int(n), 0);
        if (k <= 0) return false;
        z += k;
        n -= size_t(k);
    }
    return true;
}
static void frist(SOCKET s, DWORD ms)
{
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&ms), sizeof ms);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char *>(&ms), sizeof ms);
}

class Tcp : public Weg {
public:
    SOCKET s;
    Gcm hin, her;
    explicit Tcp(SOCKET s) : s(s), paket(SATZ + 18) {}
    ~Tcp() override { closesocket(s); }
    bool senden(const uint8_t *d, size_t n) override
    {
        raus.clear();
        while (n) {
            const size_t k = std::min(n, SATZ), a = raus.size();
            raus.resize(a + k + 18);
            uint8_t *p = raus.data() + a;
            p[0] = uint8_t(k);
            p[1] = uint8_t(k >> 8);
            if (!hin.zu(p, 2, d, k, p + 2, p + 2 + k)) return false;
            d += k;
            n -= k;
        }
        return alles_raus(s, raus.data(), raus.size());
    }
    int lesen(uint8_t *z, size_t platz) override
    {
        uint8_t l[2];
        if (!alles_rein(s, l, 2)) return -1;
        const size_t n = size_t(l[0] | l[1] << 8);
        if (!n || n > SATZ || n > platz || !alles_rein(s, paket.data(), n + 16) || !her.auf(l, 2, paket.data(), n, paket.data() + n, z)) return -1;
        return int(n);
    }
    void schliessen() override { shutdown(s, SD_BOTH); }
    bool usb() const override { return false; }
private:
    std::vector<uint8_t> raus, paket;
};

static SOCKET verbinden(const std::wstring &adresse)
{
    ADDRINFOW h = {}, *a = nullptr;
    h.ai_family = AF_INET;
    h.ai_socktype = SOCK_STREAM;
    if (GetAddrInfoW(adresse.c_str(), std::to_wstring(PORT).c_str(), &h, &a) || !a) return INVALID_SOCKET;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    u_long ohne = 1, mit = 0;
    ioctlsocket(s, FIONBIO, &ohne); // nicht länger als drei Sekunden warten
    connect(s, a->ai_addr, int(a->ai_addrlen));
    FreeAddrInfoW(a);
    fd_set da, aus;
    FD_ZERO(&da);
    FD_ZERO(&aus);
    FD_SET(s, &da);
    FD_SET(s, &aus);
    const timeval t = { 3, 0 };
    if (select(0, nullptr, &da, &aus, &t) <= 0 || !FD_ISSET(s, &da)) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    ioctlsocket(s, FIONBIO, &mit);
    const int eins = 1, platz = 65536; // kleiner Vorrat, sonst liegen hier Bilder auf Halde
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&eins), sizeof eins);
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char *>(&platz), sizeof platz);
    return s;
}

static Netz koppeln(SOCKET s, const uint8_t nonce[32], Partner &partner, const Frage &frage)
{
    Ecdh e;
    uint8_t andere[65];
    Wert32 wir;
    std::vector<uint8_t> spur(e.ich.begin(), e.ich.end());
    spur.insert(spur.end(), nonce + 16, nonce + 32);
    const Wert32 fest = sha256(spur); // festlegen, bevor der Schlüssel des Displays zu sehen ist
    if (!e.gut || !alles_raus(s, fest.data(), 32) || !alles_rein(s, andere, 65) || !alles_raus(s, e.ich.data(), 65) || !e.gemeinsam(andere, wir)) return Netz::NICHT_ERREICHBAR;
    spur.assign(e.ich.begin(), e.ich.end());
    spur.insert(spur.end(), andere, andere + 65);
    spur.insert(spur.end(), nonce, nonce + 32);
    const Wert32 h = sha256(spur);
    wchar_t zahl[8];
    swprintf(zahl, 8, L"%06u", unsigned(h[0] | h[1] << 8 | h[2] << 16 | unsigned(h[3]) << 24) % 1000000);
    const bool ja = frage(zahl, [&] {
        fd_set f;
        FD_ZERO(&f);
        FD_SET(s, &f);
        const timeval t = { 0, 0 };
        uint8_t b = 1;
        return select(0, &f, nullptr, nullptr, &t) > 0 && (recv(s, reinterpret_cast<char *>(&b), 1, MSG_PEEK) <= 0 || !b);
    });
    if (!ja) return Netz::ABGEBROCHEN;
    uint8_t b = 0;
    frist(s, 65000);
    if (!alles_rein(s, &b, 1) || !b) return Netz::ABGELEHNT;
    if (!alles_raus(s, &b, 1)) return Netz::NICHT_ERREICHBAR;
    partner.schluessel = hmac(wir, "satinos koppeln", h.data(), 32);
    memcpy(partner.id, h.data() + 8, 8);
    return Netz::VERBUNDEN;
}

Netz netz_oeffnen(const std::wstring &adresse, bool gekoppelt, Partner &partner, const Frage &frage, std::unique_ptr<Weg> &ziel)
{
    const SOCKET s = verbinden(adresse);
    if (s == INVALID_SOCKET) return Netz::NICHT_ERREICHBAR;
    auto t = std::make_unique<Tcp>(s);
    frist(s, 5000);
    uint8_t erster[20], nonce[32], ich[62] = { 'S', 'P', 'C', '1', uint8_t(gekoppelt ? 1 : 2) };
    if (!alles_rein(s, erster, 20) || memcmp(erster, "SPG1", 4) || !zufall(nonce + 16, 16)) return Netz::NICHT_ERREICHBAR;
    memcpy(nonce, erster + 4, 16);
    if (gekoppelt) memcpy(ich + 5, partner.id, 8);
    memcpy(ich + 13, nonce + 16, 16);
    wchar_t name[64] = L"";
    DWORD n = 64;
    GetComputerNameExW(ComputerNameDnsHostname, name, &n);
    const std::string u = gekappt(utf8(name), 32);
    memcpy(ich + 29, u.data(), u.size());
    if (!alles_raus(s, ich, sizeof ich)) return Netz::NICHT_ERREICHBAR;
    if (gekoppelt) {
        uint8_t ja = 0;
        if (!alles_rein(s, &ja, 1)) return Netz::NICHT_ERREICHBAR;
        if (!ja) return Netz::UNBEKANNT;
    } else if (const Netz e = koppeln(s, nonce, partner, frage); e != Netz::VERBUNDEN) {
        return e;
    }
    if (!t->her.start(hmac(partner.schluessel, "satinos display", nonce, 32)) || !t->hin.start(hmac(partner.schluessel, "satinos pc", nonce, 32))) return Netz::NICHT_ERREICHBAR;
    frist(s, 5000);
    ziel = std::move(t);
    return Netz::VERBUNDEN;
}

std::vector<std::wstring> netz_suchen()
{
    // Auf jeder Netzwerkkarte rufen, der allgemeine Rundruf ginge nur über eine davon hinaus
    std::vector<sockaddr_in> ziele;
    PMIB_IPADDRTABLE liste = nullptr;
    ULONG n = 0;
    GetIpAddrTable(nullptr, &n, FALSE);
    std::vector<uint8_t> b(n + 64);
    liste = reinterpret_cast<PMIB_IPADDRTABLE>(b.data());
    n = ULONG(b.size());
    if (!GetIpAddrTable(liste, &n, FALSE)) for (DWORD i = 0; i < liste->dwNumEntries; i++) {
        sockaddr_in a = {};
        a.sin_family = AF_INET;
        a.sin_port = htons(PORT);
        a.sin_addr.s_addr = liste->table[i].dwAddr | ~liste->table[i].dwMask;
        if (liste->table[i].dwAddr) ziele.push_back(a);
    }
    std::vector<std::wstring> gefunden;
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    const int eins = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char *>(&eins), sizeof eins);
    for (int runde = 0; runde < 3 && gefunden.empty(); runde++) {
        for (const sockaddr_in &a : ziele) sendto(s, "SatinOS?", 8, 0, reinterpret_cast<const sockaddr *>(&a), sizeof a);
        const ULONGLONG bis = GetTickCount64() + 500;
        for (ULONGLONG jetzt; (jetzt = GetTickCount64()) < bis;) {
            fd_set f;
            FD_ZERO(&f);
            FD_SET(s, &f);
            const timeval t = { 0, long(bis - jetzt) * 1000 };
            if (select(0, &f, nullptr, nullptr, &t) <= 0) break;
            char antwort[16];
            sockaddr_in von = {};
            int l = sizeof von;
            if (recvfrom(s, antwort, sizeof antwort, 0, reinterpret_cast<sockaddr *>(&von), &l) != 8 || memcmp(antwort, "SatinOS!", 8)) {
                Sleep(1);
                continue;
            }
            wchar_t text[32];
            InetNtopW(AF_INET, &von.sin_addr, text, 32);
            if (std::find(gefunden.begin(), gefunden.end(), text) == gefunden.end()) gefunden.push_back(text);
        }
    }
    closesocket(s);
    return gefunden;
}
