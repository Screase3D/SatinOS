#include "update.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <utility>
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>

#include "krypto.h"
#include "version.h"

constexpr const wchar_t *LISTE = L"/repos/Screase3D/SatinOS/releases?per_page=15";
constexpr const wchar_t *DATEI = L"/Screase3D/SatinOS/releases/download/v";

// Öffentlicher Teil des Schlüssels, mit dem auch die Firmware unterschrieben ist. RSA 3072, Exponent 65537
static const char SCHLUESSEL[] =
    "99D15AF747B5DD3A6D2C4975CF4F00EE3BB58984F13F09F5F6D355D4C18310D19A56060DE41B44B06DB2B044C1FD6D89"
    "FB37F39552563A5513A82DF62B8344156D322AAB91450EFA57101F14C60DE9B4FEC77AABA2B2FC5730924C15CCEC07BA"
    "110E748BCB5FC6324936027B2E5D1438288B741518B3A8C9D74A6C3187DFF64315E4B7AF53E869BBB4D9F50E326B1FA0"
    "7810BE94A68B5CD3BE56A9F7F8D8ACB3A259BAAE57ABDC5094C993C0A016D43AF6772A4B4160CF6F617A80E8A432DE86"
    "208153D787B0A91CDAE9CB2C3CC09375ACF6D042A04EEB6CC4003C298527A8131AF2C94058ACC7B0A2C9879DF33E8A6A"
    "29F702A2C4450F76F533593F7BDDFF952F8754668318E1967AEC79358FD7E1E0354CE4A82AEDC30A89899B53C86C0EB9"
    "8FDE7747A8EA79766314C141077E32B72D6BFD482D35FFD19BC92607B1280E7322205E6D8CE45A90B0FD9CB265294BF4"
    "30A7C144BB36D535C2A52C305E8F0DB3B09A09477265D7946BB0F912FB10112BE4DA6DD8CA7B332D3EADE16093278849";

static std::mutex s_m;
static Update s_u;
static bool s_beschaeftigt;
static void (*s_geaendert)();

template <class F> static void stand(F aendern)
{
    {
        std::lock_guard l(s_m);
        aendern(s_u);
    }
    if (s_geaendert) s_geaendert();
}
Update update_stand()
{
    std::lock_guard l(s_m);
    return s_u;
}

// ---- Versionen ----

struct Zahlen { int a[3] = {}, beta = -1; bool gut = false; }; // beta -1: fertige Version
static Zahlen zerlegen(const std::string &v)
{
    Zahlen z;
    char rest[16] = "";
    int ende = 0;
    const int n = sscanf(v.c_str(), "%4d.%4d.%4d%n%15s", &z.a[0], &z.a[1], &z.a[2], &ende, rest);
    if (n < 3) return z;
    if (n == 3) z.gut = size_t(ende) == v.size();
    else z.gut = sscanf(rest, "-beta.%4d%n", &z.beta, &ende) == 1 && !rest[ende] && z.beta >= 0;
    return z;
}
int versionen_vergleichen(const std::string &a, const std::string &b)
{
    const Zahlen x = zerlegen(a), y = zerlegen(b);
    if (!x.gut || !y.gut) return int(x.gut) - int(y.gut);
    for (int i = 0; i < 3; i++) if (x.a[i] != y.a[i]) return x.a[i] - y.a[i];
    return (x.beta < 0 ? 1 << 20 : x.beta) - (y.beta < 0 ? 1 << 20 : y.beta);
}

std::string neueste_version(const std::string &j, bool beta)
{
    static const char FELD[] = "\"tag_name\"";
    std::string beste;
    for (size_t p = 0; (p = j.find(FELD, p)) != std::string::npos;) {
        p = j.find('"', p + sizeof FELD - 1);
        const size_t e = p == std::string::npos ? p : j.find('"', p + 1);
        if (e == std::string::npos) break;
        std::string v = j.substr(p + 1, e - p - 1);
        p = e;
        if (v.empty() || v[0] != 'v') continue;
        v.erase(0, 1);
        const Zahlen z = zerlegen(v);
        if (z.gut && (beta || z.beta < 0) && (beste.empty() || versionen_vergleichen(v, beste) > 0)) beste = v;
    }
    return beste;
}

// ---- Unterschrift ----

static std::vector<uint8_t> hex(const char *t)
{
    std::vector<uint8_t> z;
    for (; t[0] && t[1]; t += 2) {
        const char b[3] = { t[0], t[1], 0 };
        z.push_back(uint8_t(strtoul(b, nullptr, 16)));
    }
    return z;
}
// RSA-PSS über SHA-256, 32 Byte Salz
static bool unterschrift_gut(const char *schluessel, const std::string &text, std::vector<uint8_t> u)
{
    const std::vector<uint8_t> n = hex(schluessel);
    const BCRYPT_RSAKEY_BLOB kopf = { BCRYPT_RSAPUBLIC_MAGIC, 3072, 3, 384, 0, 0 };
    std::vector<uint8_t> b(sizeof kopf);
    memcpy(b.data(), &kopf, sizeof kopf);
    b.insert(b.end(), { 1, 0, 1 });
    b.insert(b.end(), n.begin(), n.end());
    if (n.size() != 384 || u.size() != 384) return false;
    Wert32 h = sha256({ text.begin(), text.end() });
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE k = nullptr;
    BCRYPT_PSS_PADDING_INFO pss = { BCRYPT_SHA256_ALGORITHM, 32 };
    const bool ok = !BCryptOpenAlgorithmProvider(&alg, BCRYPT_RSA_ALGORITHM, nullptr, 0) && !BCryptImportKeyPair(alg, nullptr, BCRYPT_RSAPUBLIC_BLOB, &k, b.data(), ULONG(b.size()), 0) &&
                    !BCryptVerifySignature(k, &pss, h.data(), 32, u.data(), 384, BCRYPT_PAD_PSS);
    if (k) BCryptDestroyKey(k);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}
// Die Version steht mit drin: Eine ältere Datei lässt sich nicht als neue ausgeben
static std::string zettel(const std::string &version, const std::vector<uint8_t> &datei)
{
    std::string t = "SatinOS.exe\n" + version + "\n";
    char z[3];
    for (const uint8_t b : sha256(datei)) snprintf(z, sizeof z, "%02x", b), t += z;
    return t + "\n";
}

// ---- Netz ----

static bool holen(const wchar_t *rechner, const std::wstring &pfad, size_t hoechstens, std::vector<uint8_t> &z)
{
    z.clear();
    const HINTERNET s = WinHttpOpen(L"SatinOS", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (s) WinHttpSetTimeouts(s, 10000, 10000, 20000, 20000);
    const HINTERNET v = s ? WinHttpConnect(s, rechner, INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
    const HINTERNET a = v ? WinHttpOpenRequest(v, L"GET", pfad.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    DWORD code = 0, n = sizeof code;
    bool ok = a && WinHttpSendRequest(a, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(a, nullptr) &&
              WinHttpQueryHeaders(a, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &n, WINHTTP_NO_HEADER_INDEX) && code == 200;
    uint8_t b[16384];
    while (ok && (ok = WinHttpReadData(a, b, sizeof b, &n)) && n) {
        z.insert(z.end(), b, b + n);
        ok = z.size() <= hoechstens;
    }
    if (a) WinHttpCloseHandle(a);
    if (v) WinHttpCloseHandle(v);
    if (s) WinHttpCloseHandle(s);
    return ok;
}

// ---- Ablauf ----

static bool belegen()
{
    std::lock_guard l(s_m);
    return !std::exchange(s_beschaeftigt, true);
}
static void fertig_damit()
{
    std::lock_guard l(s_m);
    s_beschaeftigt = false;
}

static void suchen()
{
    if (!belegen()) return;
    stand([](Update &u) { u.lage = Update::SUCHT; });
    std::vector<uint8_t> j;
    const bool ok = holen(L"api.github.com", LISTE, 4 << 20, j);
    // Betaversionen nur, wenn schon eine läuft
    const std::string v = ok ? neueste_version({ j.begin(), j.end() }, std::string(VERSION).find("-beta.") != std::string::npos) : "";
    const bool neu = !v.empty() && versionen_vergleichen(v, VERSION) > 0;
    stand([&](Update &u) { u = { neu ? Update::NEU : ok ? Update::NICHTS : Update::FEHLER, { v.begin(), v.end() }, ok ? L"" : L"GitHub antwortet nicht." }; });
    fertig_damit();
}

static std::wstring ich()
{
    wchar_t p[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    return p;
}

static const std::wstring s_pfad = ich(); // vor dem Umbenennen gemerkt

static std::wstring einspielen(const std::string &version)
{
    const std::wstring ort = DATEI + std::wstring(version.begin(), version.end()) + L"/SatinOS.exe";
    std::vector<uint8_t> datei, u;
    if (!holen(L"github.com", ort, 32 << 20, datei)) return L"Herunterladen hat nicht geklappt.";
    if (!holen(L"github.com", ort + L".sig", 4096, u)) return L"Zu dieser Version fehlt die Unterschrift.";
    if (!unterschrift_gut(SCHLUESSEL, zettel(version, datei), u)) return L"Die Unterschrift stimmt nicht. Nichts geändert.";
    const std::wstring neu = s_pfad + L".neu", alt = s_pfad + L".alt";
    FILE *f = _wfopen(neu.c_str(), L"wb");
    if (!f) return L"In diesen Ordner darf SatinOS nicht schreiben.";
    const bool ganz = fwrite(datei.data(), 1, datei.size(), f) == datei.size();
    if (fclose(f) || !ganz) {
        DeleteFileW(neu.c_str());
        return L"Der Datenträger ist voll.";
    }
    // Eine laufende Datei lässt sich nicht überschreiben, aber umbenennen
    DeleteFileW(alt.c_str());
    if (!MoveFileW(s_pfad.c_str(), alt.c_str())) {
        DeleteFileW(neu.c_str());
        return L"Die Datei ließ sich nicht austauschen.";
    }
    if (!MoveFileW(neu.c_str(), s_pfad.c_str())) {
        MoveFileW(alt.c_str(), s_pfad.c_str());
        return L"Die Datei ließ sich nicht austauschen.";
    }
    return L"";
}

void update_start(void (*geaendert)())
{
    s_geaendert = geaendert;
    std::thread([] {
        Sleep(5000);
        while (true) {
            if (update_stand().lage != Update::NEU) suchen();
            Sleep(24 * 3600 * 1000);
        }
    }).detach();
}
void update_suchen() { std::thread(suchen).detach(); }
void update_laden(void (*fertig)())
{
    std::thread([fertig] {
        if (!belegen()) return;
        const std::wstring v = update_stand().version;
        stand([](Update &u) { u.lage = Update::LAEDT; });
        const std::wstring fehler = einspielen({ v.begin(), v.end() });
        if (fehler.empty()) {
            fertig(); // bleibt belegt, das Programm endet
            return;
        }
        stand([&](Update &u) { u.lage = Update::FEHLER, u.fehler = fehler; });
        fertig_damit();
    }).detach();
}

bool update_neustart()
{
    std::wstring b = L"\"" + s_pfad + L"\" --nach-update " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW s = {};
    s.cb = sizeof s;
    PROCESS_INFORMATION p = {};
    if (!CreateProcessW(s_pfad.c_str(), b.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &s, &p)) return false;
    AllowSetForegroundWindow(p.dwProcessId);
    CloseHandle(p.hThread);
    CloseHandle(p.hProcess);
    return true;
}
void update_aufraeumen(unsigned long warten_auf)
{
    if (const HANDLE p = warten_auf ? OpenProcess(SYNCHRONIZE, FALSE, warten_auf) : nullptr) {
        WaitForSingleObject(p, 15000);
        CloseHandle(p);
    }
    DeleteFileW((s_pfad + L".alt").c_str());
}

// Unterschrift eines eigens dafür erzeugten und wieder gelöschten Schlüssels über "SatinOS.exe\n1.2.3\nabc\n"
bool update_selbsttest(std::string &bericht)
{
    static const char N[] =
    "E01B2344433FD1525628DEB94EC907A765002ABBBD68E6FEB422C5D63AFE05983AE4D332226434D6172906EFE52D2ECD"
    "3D621B7CD4C44532B07807D4AA840C9D223D91FAFF28FFD4AFCBA15DEFCDAA206981D6CDDA360510758A83A84EAF3DE0"
    "700DB1C1E1DC43EA3FC45B5219FB78216E6D135C4FD447C390CA8175904CEB757F652120D9581BB57DD67A5C7253D820"
    "39F2E126283BA9D866DD2AC6F0D5B797B0E63E4B1CED65F3568C5C70BC54E9F874B93E592F07B74802127828294290E8"
    "01AFFF257A5492234A30BB7421359F07DDBBC82E1546662CECC50BB4C8F3AB838276A264B30696476104A7D478347017"
    "BB74CA32A6D2E3C535D8D9A59EF28F6F738264FB61A83BE4AD0063FDE405E25FFC823E90B9DFD55AA9DCF793241DAE10"
    "D97D556A6DA90B14827A16107A230969DA5E3D1CDDCB856D19E5C1B5126DBFF1C62B4D21CFFC910892C60EE51AA0560D"
    "A76CB742C4817C31D96FE8B144F6BA0F24FD683D6ECB66EC6F38A7062A8A4525B81617ABD47A58D97A95D658CBEA06DB";
    static const char U[] =
    "7FDAF399E0F5BB17AD48FE9DE847E5EF2D37EBC58AA8659CE64C9F6D8EF97BAC333A92BF41D9BE39C39B0F4157A76776"
    "69EFDCF6FC12238B90BCA689016A7DD11422BA6B4D834E1D0061B382E4C063D6139463836D561F71E01857F4435B1C95"
    "7C2216ADAF849285ADE69B3558865CE663BFC2A9EEEECCAF377B657A8DA0400BC7F33C9CC9B5BC01552CAFC34E6241E1"
    "0A1277895EEF629F0E9EAC49479E43CFA185B57F8277109B1090E6F4A07BBFF3FC2533C32268E346B66329CE1ADD10AC"
    "9FFFD7E1180C077C081E2B52988BE80A82B99D20BD5275EF1BC4F94AA5B5B4BFCDA5CDCB006A6D029E4712E8567F43B3"
    "6F49EAEDE047C1C1FF38879AD8D5FE3C9A43824444957199EBA7B7559DB6E3A43577DC863642E13DD790D218080A567A"
    "470B0293B2A89CB4B7E918513BE25D69D9F94DF6FD2CB2814DDBED782BD536B5924ED4DB5A93885C087F2EBE793FCE1C"
    "3D08D7D638E3870C130997EAEA838871D2D37A62ADCCF92FC9100C2B542B98AAD1F4939FE4A13F2F2523430B6EB3CF18";
    const std::string t = "SatinOS.exe\n1.2.3\nabc\n";
    std::vector<uint8_t> falsch = hex(U);
    falsch[100] ^= 1;
    bool gut = unterschrift_gut(N, t, hex(U)) && !unterschrift_gut(N, t, falsch) && !unterschrift_gut(N, t + "x", hex(U)) && !unterschrift_gut(SCHLUESSEL, t, hex(U));
    const auto v = versionen_vergleichen;
    gut = gut && v("0.7.0", "0.7.0-beta.9") > 0 && v("0.7.0-beta.10", "0.7.0-beta.9") > 0 && v("0.10.0", "0.9.9") > 0 && !v("1.2.3", "1.2.3") && v("entwurf", "0.1.0") < 0 && v("0.7.0-absturz.1", "0.1.0") < 0;
    const std::string j = R"([{"tag_name": "v0.7.0-beta.2"},{"tag_name":"v0.6.0"},{"tag_name":"v0.9.0-absturz.1"},{"tag_name":"v9.9.9/../x"},{"tag_name":"v0.7.0-beta.10"}])";
    gut = gut && neueste_version(j, true) == "0.7.0-beta.10" && neueste_version(j, false) == "0.6.0" && neueste_version("{", true).empty();
    bericht += std::string("Updates prüfen: ") + (gut ? "ok" : "FEHLER") + "\n";
    return gut;
}
