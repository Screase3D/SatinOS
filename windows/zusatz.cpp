#include "zusatz.h"

#include <cstdio>
#include <cstring>
#include <vector>
#include <windows.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <shellapi.h>

#include "aufnahme.h"

// ---- Ohne besondere Rechte: was ist da, ein- und ausschalten, Auflösung ----

// Das Gerät im Gerätemanager. tun bekommt es, solange die Liste offen ist.
template <class F> static bool geraet(F tun)
{
    static const GUID ANZEIGE = { 0x4D36E968, 0xE325, 0x11CE, { 0xBF, 0xC1, 0x08, 0x00, 0x2B, 0xE1, 0x03, 0x18 } };
    const HDEVINFO l = SetupDiGetClassDevsW(&ANZEIGE, nullptr, nullptr, DIGCF_PRESENT);
    if (l == INVALID_HANDLE_VALUE) return false;
    bool da = false;
    SP_DEVINFO_DATA d = {};
    d.cbSize = sizeof d;
    for (DWORD i = 0; !da && SetupDiEnumDeviceInfo(l, i, &d); i++) {
        wchar_t id[512] = L""; // mehrere, jede mit 0 beendet
        if (!SetupDiGetDeviceRegistryPropertyW(l, &d, SPDRP_HARDWAREID, nullptr, reinterpret_cast<BYTE *>(id), sizeof id - 4, nullptr)) continue;
        for (const wchar_t *p = id; *p; p += wcslen(p) + 1) da = da || !_wcsicmp(p, L"Root\\MttVDD") || !_wcsicmp(p, L"MttVDD");
        if (da) tun(l, d);
    }
    SetupDiDestroyDeviceInfoList(l);
    return da;
}

// Der Treiber meldet mehrere Ausgänge, nur an einem hängt ein Monitor
static std::wstring ausgang(bool &an)
{
    DISPLAY_DEVICEW a = {}, m = {};
    a.cb = sizeof a;
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &a, 0); i++, a.cb = sizeof a) {
        m.cb = sizeof m;
        if (wcscmp(a.DeviceString, ZUSATZ_TREIBER) || !EnumDisplayDevicesW(a.DeviceName, 0, &m, 0)) continue;
        an = a.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP;
        return a.DeviceName;
    }
    return L"";
}

static bool kennt_groesse(const std::wstring &name)
{
    DEVMODEW d = {};
    d.dmSize = sizeof d;
    for (DWORD i = 0; EnumDisplaySettingsExW(name.c_str(), i, &d, 0); i++) if (d.dmPelsWidth == BREIT && d.dmPelsHeight == HOCH) return true;
    return false;
}

Zusatz zusatz_stand()
{
    Zusatz z;
    z.treiber = geraet([](HDEVINFO, SP_DEVINFO_DATA &) {});
    const std::wstring n = ausgang(z.an);
    if (!n.empty()) z.treiber = true;
    DEVMODEW d = {};
    d.dmSize = sizeof d;
    if (z.an && EnumDisplaySettingsExW(n.c_str(), ENUM_CURRENT_SETTINGS, &d, 0)) {
        z.breit = int(d.dmPelsWidth);
        z.hoch = int(d.dmPelsHeight);
    }
    z.passt = z.breit == BREIT && z.hoch == HOCH;
    return z;
}

// Nimmt den ausgeschalteten Monitor in die laufende Aufteilung auf, alle anderen bleiben, wie sie sind
static bool dazunehmen(const std::wstring &name)
{
    const auto fragen = [](UINT32 was, std::vector<DISPLAYCONFIG_PATH_INFO> &p, std::vector<DISPLAYCONFIG_MODE_INFO> &m) {
        UINT32 np = 0, nm = 0;
        if (GetDisplayConfigBufferSizes(was, &np, &nm)) return false;
        p.resize(np);
        m.resize(nm);
        if (QueryDisplayConfig(was, &np, p.data(), &nm, m.data(), nullptr)) return false;
        p.resize(np);
        m.resize(nm);
        return true;
    };
    std::vector<DISPLAYCONFIG_PATH_INFO> p, alle;
    std::vector<DISPLAYCONFIG_MODE_INFO> m, egal;
    if (!fragen(QDC_ONLY_ACTIVE_PATHS, p, m) || !fragen(QDC_ALL_PATHS, alle, egal)) return false;
    for (DISPLAYCONFIG_PATH_INFO a : alle) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME q = {};
        q.header = { DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof q, a.sourceInfo.adapterId, a.sourceInfo.id };
        if (!a.targetInfo.targetAvailable || DisplayConfigGetDeviceInfo(&q.header) || name != q.viewGdiDeviceName) continue;
        a.flags = DISPLAYCONFIG_PATH_ACTIVE;
        a.sourceInfo.modeInfoIdx = a.targetInfo.modeInfoIdx = DISPLAYCONFIG_PATH_MODE_IDX_INVALID;
        p.push_back(a);
        return SetDisplayConfig(UINT32(p.size()), p.data(), UINT32(m.size()), m.data(), SDC_APPLY | SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_ALLOW_CHANGES | SDC_SAVE_TO_DATABASE) == ERROR_SUCCESS;
    }
    return false;
}

static bool stellen(const std::wstring &name)
{
    DEVMODEW d = {};
    d.dmSize = sizeof d;
    d.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    d.dmPelsWidth = BREIT;
    d.dmPelsHeight = HOCH;
    return ChangeDisplaySettingsExW(name.c_str(), &d, nullptr, CDS_UPDATEREGISTRY, nullptr) == DISP_CHANGE_SUCCESSFUL;
}

std::wstring zusatz_einschalten()
{
    bool an = false;
    std::wstring n = ausgang(an);
    if (n.empty() || !kennt_groesse(n)) {
        wchar_t ich[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, ich, MAX_PATH);
        SHELLEXECUTEINFOW e = {};
        e.cbSize = sizeof e;
        e.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
        e.lpVerb = L"runas";
        e.lpFile = ich;
        e.lpParameters = L"--zusatz";
        if (!ShellExecuteExW(&e) || !e.hProcess) return L"Ohne Administratorrechte lässt sich der Treiber nicht einrichten.";
        DWORD r = 1;
        if (!WaitForSingleObject(e.hProcess, 60000)) GetExitCodeProcess(e.hProcess, &r);
        CloseHandle(e.hProcess);
        if (r == 2) return L"Die Einstellungen des Treibers wurden nicht gefunden.";
        if (r) return L"Der Treiber ließ sich nicht einrichten.";
        for (int i = 0; i < 40; i++) { // der Monitor meldet sich nach dem Neustart des Treibers wieder an
            Sleep(300);
            n = ausgang(an);
            if (!n.empty() && kennt_groesse(n)) break;
        }
        if (n.empty()) return L"Der Treiber meldet keinen Monitor. In Virtual Driver Control die Anzahl auf 1 stellen.";
    }
    if (!an) {
        if (!dazunehmen(n)) return L"Windows lehnt ab. In den Anzeigeeinstellungen „Desktop auf diese Anzeige erweitern“ wählen.";
        for (int i = 0; i < 20 && !an; i++) Sleep(200), n = ausgang(an);
    }
    if (!stellen(n)) return kennt_groesse(n) ? L"Windows hat die Auflösung abgelehnt." : L"Der Treiber bietet 1024 x 600 nicht an.";
    return L"";
}

std::wstring zusatz_ausschalten()
{
    bool an = false;
    const std::wstring n = ausgang(an);
    if (n.empty() || !an) return L"";
    DEVMODEW d = {};
    d.dmSize = sizeof d;
    d.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_POSITION; // Größe 0 nimmt ihn vom Schreibtisch
    return ChangeDisplaySettingsExW(n.c_str(), &d, nullptr, CDS_UPDATEREGISTRY, nullptr) == DISP_CHANGE_SUCCESSFUL ? L"" : L"Windows hat das Ausschalten abgelehnt.";
}

// ---- Mit Administratorrechten ----

bool zusatz_eintragen(std::string &x)
{
    const size_t a = x.find("<resolutions>"), e = x.find("</resolutions>");
    if (a == std::string::npos || e == std::string::npos || e < a) return false;
    for (size_t p = a; (p = x.find("<resolution>", p)) < e; p++) {
        const size_t s = x.find("</resolution>", p);
        const auto zahl = [&](const char *n) { const size_t w = x.find(n, p); return w < s ? atoi(x.c_str() + w + strlen(n)) : 0; };
        if (zahl("<width>") == BREIT && zahl("<height>") == HOCH) return true;
    }
    x.insert(e, "    <resolution>\r\n            <width>1024</width>\r\n            <height>600</height>\r\n            <refresh_rate>60</refresh_rate>\r\n        </resolution>\r\n    ");
    return true;
}

static bool lesen(const std::wstring &datei, std::string &t)
{
    FILE *f = _wfopen(datei.c_str(), L"rb");
    if (!f) return false;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) && t.size() < 1 << 20;) t.append(b, n);
    fclose(f);
    return true;
}

int zusatz_einrichten()
{
    wchar_t ort[MAX_PATH] = L"";
    DWORD n = sizeof ort;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\MikeTheTech\\VirtualDisplayDriver", L"VDDPATH", RRF_RT_REG_SZ, nullptr, ort, &n) || !ort[0]) lstrcpyW(ort, L"C:\\VirtualDisplayDriver");
    const std::wstring datei = std::wstring(ort) + L"\\vdd_settings.xml";
    std::string x;
    if (!lesen(datei, x)) return 2;
    const std::string vorher = x;
    if (!zusatz_eintragen(x)) return 2;
    if (x != vorher) {
        CopyFileW(datei.c_str(), (datei + L".vor-satinos").c_str(), TRUE); // nur beim ersten Mal
        FILE *f = _wfopen(datei.c_str(), L"wb");
        if (!f) return 3;
        const bool ganz = fwrite(x.data(), 1, x.size(), f) == x.size();
        if (fclose(f) || !ganz) return 3;
    }
    bool ok = false;
    geraet([&](HDEVINFO l, SP_DEVINFO_DATA &d) { // aus und wieder an, dann liest er die Einstellungen neu
        const auto schalten = [&](DWORD was) {
            SP_PROPCHANGE_PARAMS p = {};
            p.ClassInstallHeader.cbSize = sizeof p.ClassInstallHeader;
            p.ClassInstallHeader.InstallFunction = DIF_PROPERTYCHANGE;
            p.StateChange = was;
            p.Scope = DICS_FLAG_GLOBAL;
            return SetupDiSetClassInstallParamsW(l, &d, &p.ClassInstallHeader, sizeof p) && SetupDiCallClassInstaller(DIF_PROPERTYCHANGE, l, &d);
        };
        schalten(DICS_DISABLE);
        Sleep(1000);
        ok = schalten(DICS_ENABLE);
    });
    return ok ? 0 : 4;
}
