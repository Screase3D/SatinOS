#include "werte.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <windows.h>
#include <dxgi.h>
#include <pdh.h>
#include <pdhmsg.h>

#include "text.h"

// ---- Temperatur, Lüfter und Takt der Grafikkarte. Dieselbe Quelle wie im Task-Manager, für alle Hersteller. ----
// Die Angaben stehen in d3dkmthk.h aus dem Windows-SDK, die fehlt bei MinGW.

struct KarteOeffnen { LUID luid; UINT griff; };
struct KarteZu { UINT griff; };
struct KarteFragen { UINT griff; UINT art; void *daten; UINT groesse; };
struct Leistung { // D3DKMT_ADAPTER_PERFDATA
    UINT32 karte;
    ULONGLONG speicher_takt, speicher_takt_max, speicher_takt_max_oc, speicher_rate, pcie_rate;
    ULONG luefter, watt, temperatur; // U/min, Zehntel Prozent vom Höchstwert, Zehntel Grad
    UCHAR stufe;
};
struct Knoten { // D3DKMT_NODE_PERFDATA
    UINT32 knoten, karte;
    ULONGLONG takt, takt_max, takt_max_oc; // Hz
    ULONG spannung, spannung_max, spannung_max_oc;
    ULONGLONG uebergang;
};
constexpr UINT FRAGE_KNOTEN = 61, FRAGE_KARTE = 62;
using Auf = LONG(APIENTRY *)(KarteOeffnen *);
using Zu = LONG(APIENTRY *)(const KarteZu *);
using Fragen = LONG(APIENTRY *)(const KarteFragen *);

static Auf s_auf;
static Zu s_zu;
static Fragen s_fragen;

// ---- NVIDIA sagt über seine eigene Bibliothek auch die Leistung in Watt ----

static int (*s_nv_takt)(void *, int, unsigned *);
static int (*s_nv_watt)(void *, unsigned *);
static void *s_nv_karte;

static void nvidia_start()
{
    const HMODULE lib = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib) return;
    const auto holen = [&](const char *n) { return reinterpret_cast<void *>(GetProcAddress(lib, n)); };
    const auto start = reinterpret_cast<int (*)()>(holen("nvmlInit_v2"));
    const auto karte = reinterpret_cast<int (*)(unsigned, void **)>(holen("nvmlDeviceGetHandleByIndex_v2"));
    s_nv_takt = reinterpret_cast<int (*)(void *, int, unsigned *)>(holen("nvmlDeviceGetClockInfo"));
    s_nv_watt = reinterpret_cast<int (*)(void *, unsigned *)>(holen("nvmlDeviceGetPowerUsage"));
    if (!start || !karte || start() || karte(0, &s_nv_karte)) s_nv_karte = nullptr;
}

// ---- ----

static PDH_HQUERY s_frage;
static PDH_HCOUNTER s_cpu, s_cpu_takt, s_gpu, s_vram, s_lesen, s_schreiben;
static double s_grundtakt, s_vram_gesamt;
static LUID s_luid;
static UINT s_hersteller;
static std::string s_cpu_name, s_gpu_name;
static ULONGLONG s_rein, s_raus, s_netz_zeit, s_last[3];

static PDH_HCOUNTER zaehler(const wchar_t *pfad)
{
    PDH_HCOUNTER c = nullptr;
    return PdhAddEnglishCounterW(s_frage, pfad, 0, &c) == ERROR_SUCCESS ? c : nullptr;
}

static bool wert(PDH_HCOUNTER c, double &z, DWORD art = PDH_FMT_DOUBLE | PDH_FMT_NOCAP100)
{
    PDH_FMT_COUNTERVALUE v;
    if (!c || PdhGetFormattedCounterValue(c, art, nullptr, &v) != ERROR_SUCCESS || (v.CStatus != PDH_CSTATUS_VALID_DATA && v.CStatus != PDH_CSTATUS_NEW_DATA)) return false;
    z = v.doubleValue;
    return true;
}

template <class F> static void alle(PDH_HCOUNTER c, F tun)
{
    DWORD groesse = 0, n = 0;
    if (!c || PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &groesse, &n, nullptr) != LONG(PDH_MORE_DATA)) return;
    std::vector<uint8_t> b(groesse + 1024);
    groesse = DWORD(b.size());
    auto *v = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(b.data());
    if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &groesse, &n, v) != ERROR_SUCCESS) return;
    for (DWORD i = 0; i < n; i++) if (v[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || v[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA) tun(v[i].szName, v[i].FmtValue.doubleValue);
}

static std::string kuerzen(std::string s)
{
    for (const char *weg : { "(R)", "(TM)", "(r)", "(tm)", " CPU", " Processor", "NVIDIA ", "AMD " }) for (size_t i; (i = s.find(weg)) != std::string::npos;) s.erase(i, strlen(weg));
    if (const size_t i = s.find(" @"); i != std::string::npos) s.resize(i);
    for (size_t i; (i = s.find("  ")) != std::string::npos;) s.erase(i, 1);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(0, 1);
    return s;
}

void werte_start()
{
    wchar_t t[256] = L"";
    DWORD n = sizeof t, mhz = 0, k = sizeof mhz;
    const wchar_t *ort = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
    if (!RegGetValueW(HKEY_LOCAL_MACHINE, ort, L"ProcessorNameString", RRF_RT_REG_SZ, nullptr, t, &n)) s_cpu_name = kuerzen(utf8(t));
    if (!RegGetValueW(HKEY_LOCAL_MACHINE, ort, L"~MHz", RRF_RT_REG_DWORD, nullptr, &mhz, &k)) s_grundtakt = mhz;

    // Die Karte mit dem meisten eigenen Speicher, sonst stünde bei Notebooks oft die sparsame da
    IDXGIFactory1 *f = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&f)))) {
        IDXGIAdapter1 *a;
        for (UINT i = 0; SUCCEEDED(f->EnumAdapters1(i, &a)); i++) {
            DXGI_ADAPTER_DESC1 b;
            if (SUCCEEDED(a->GetDesc1(&b)) && !(b.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && (s_gpu_name.empty() || double(b.DedicatedVideoMemory) > s_vram_gesamt)) {
                s_gpu_name = kuerzen(utf8(b.Description));
                s_vram_gesamt = double(b.DedicatedVideoMemory);
                s_luid = b.AdapterLuid;
                s_hersteller = b.VendorId;
            }
            a->Release();
        }
        f->Release();
    }
    const HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
    s_auf = reinterpret_cast<Auf>(reinterpret_cast<void *>(GetProcAddress(gdi, "D3DKMTOpenAdapterFromLuid")));
    s_zu = reinterpret_cast<Zu>(reinterpret_cast<void *>(GetProcAddress(gdi, "D3DKMTCloseAdapter")));
    s_fragen = reinterpret_cast<Fragen>(reinterpret_cast<void *>(GetProcAddress(gdi, "D3DKMTQueryAdapterInfo")));
    if (s_hersteller == 0x10DE) nvidia_start();

    if (PdhOpenQueryW(nullptr, 0, &s_frage) != ERROR_SUCCESS) return;
    s_cpu = zaehler(L"\\Processor Information(_Total)\\% Processor Utility"); // wie im Task-Manager, kann über 100 gehen
    s_cpu_takt = zaehler(L"\\Processor Information(_Total)\\% Processor Performance");
    wchar_t p[200];
    swprintf(p, 200, L"\\GPU Engine(*luid_0x%08lX_0x%08lX*)\\Utilization Percentage", ULONG(s_luid.HighPart), ULONG(s_luid.LowPart));
    s_gpu = zaehler(p);
    swprintf(p, 200, L"\\GPU Adapter Memory(luid_0x%08lX_0x%08lX*)\\Dedicated Usage", ULONG(s_luid.HighPart), ULONG(s_luid.LowPart));
    s_vram = zaehler(p);
    s_lesen = zaehler(L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec");
    s_schreiben = zaehler(L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec");
    PdhCollectQueryData(s_frage);
}

// Auslastung aus den Zeiten des Systems, falls der Zähler fehlt
static bool cpu_einfach(double &z)
{
    FILETIME leer, kern, nutzer;
    if (!GetSystemTimes(&leer, &kern, &nutzer)) return false;
    const auto zahl = [](const FILETIME &f) { return ULONGLONG(f.dwHighDateTime) << 32 | f.dwLowDateTime; };
    const ULONGLONG l = zahl(leer), k = zahl(kern), n = zahl(nutzer); // im Kern ist der Leerlauf enthalten
    const double alles = double(k + n - s_last[1] - s_last[2]), frei = double(l - s_last[0]);
    const bool gut = s_last[1] && alles > 0;
    s_last[0] = l, s_last[1] = k, s_last[2] = n;
    z = 100 * (1 - frei / alles);
    return gut;
}

std::string werte_lesen()
{
    std::string z;
    const auto dazu = [&](const char *name, double w) {
        char b[64];
        if (std::isfinite(w)) snprintf(b, sizeof b, "%s=%.1f\n", name, w), z += b;
    };
    double w, t;
    if (s_frage) PdhCollectQueryData(s_frage);
    double einfach;
    const bool da = cpu_einfach(einfach);
    if (wert(s_cpu, w)) dazu("cpu", std::fmin(100, w));
    else if (da) dazu("cpu", einfach);
    if (s_grundtakt && wert(s_cpu_takt, t) && t > 0) dazu("cpu_mhz", s_grundtakt * t / 100);
    MEMORYSTATUSEX m = {};
    m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m)) {
        dazu("ram", double(m.ullTotalPhys - m.ullAvailPhys) / 1048576);
        dazu("ram_gesamt", double(m.ullTotalPhys) / 1048576);
    }

    // Je Programm und Einheit ein Zähler. Wie der Task-Manager: je Einheit zusammenzählen, die am stärksten belastete gilt.
    std::map<std::wstring, double> einheit;
    alle(s_gpu, [&](const wchar_t *name, double v) {
        const wchar_t *p = wcsstr(name, L"_phys_");
        einheit[p ? p : name] += v;
    });
    if (!einheit.empty()) {
        double hoch = 0;
        for (const auto &e : einheit) hoch = std::fmax(hoch, e.second);
        dazu("gpu", std::fmin(100, hoch));
    }
    double vram = 0;
    bool vram_da = false;
    alle(s_vram, [&](const wchar_t *, double v) { vram += v, vram_da = true; });
    if (vram_da && s_vram_gesamt > 0) {
        dazu("vram", vram / 1048576);
        dazu("vram_gesamt", s_vram_gesamt / 1048576);
    }
    KarteOeffnen a = { s_luid, 0 };
    if (s_auf && s_zu && s_fragen && !s_gpu_name.empty() && !s_auf(&a)) {
        Leistung l = {};
        const KarteFragen f = { a.griff, FRAGE_KARTE, &l, sizeof l };
        if (!s_fragen(&f)) { // 0 heißt: Der Treiber sagt es nicht
            if (l.temperatur) dazu("gpu_temp", l.temperatur / 10.0);
            if (l.luefter && l.luefter < 20000) dazu("gpu_luefter", l.luefter);
        }
        Knoten k = {};
        const KarteFragen g = { a.griff, FRAGE_KNOTEN, &k, sizeof k };
        unsigned u;
        if (s_nv_karte && s_nv_takt && !s_nv_takt(s_nv_karte, 0, &u)) dazu("gpu_mhz", u);
        else if (!s_fragen(&g) && k.takt) dazu("gpu_mhz", double(k.takt) / 1e6);
        if (s_nv_karte && s_nv_watt && !s_nv_watt(s_nv_karte, &u)) dazu("gpu_watt", u / 1000.0);
        const KarteZu zu = { a.griff };
        s_zu(&zu);
    }

    MIB_IF_TABLE2 *netze = nullptr;
    if (!GetIfTable2(&netze)) {
        ULONGLONG rein = 0, raus = 0;
        for (ULONG i = 0; i < netze->NumEntries; i++) {
            const MIB_IF_ROW2 &r = netze->Table[i];
            if (!r.InterfaceAndOperStatusFlags.HardwareInterface || r.OperStatus != IfOperStatusUp) continue; // VPN und VM zählen sonst doppelt
            rein += r.InOctets;
            raus += r.OutOctets;
        }
        FreeMibTable(netze);
        const ULONGLONG jetzt = GetTickCount64();
        if (s_netz_zeit && jetzt > s_netz_zeit && rein >= s_rein && raus >= s_raus) {
            dazu("empfang", double(rein - s_rein) / 1.024 / double(jetzt - s_netz_zeit));
            dazu("senden", double(raus - s_raus) / 1.024 / double(jetzt - s_netz_zeit));
        }
        s_rein = rein, s_raus = raus, s_netz_zeit = jetzt;
    }
    if (wert(s_lesen, w)) dazu("lesen", w / 1024);
    if (wert(s_schreiben, w)) dazu("schreiben", w / 1024);
    dazu("laufzeit", double(GetTickCount64() / 60000));
    if (!s_cpu_name.empty()) z += "cpu_name=" + s_cpu_name + "\n";
    if (!s_gpu_name.empty()) z += "gpu_name=" + s_gpu_name + "\n";
    return z;
}
