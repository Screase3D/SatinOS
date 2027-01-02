#include "steuern.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <endpointvolume.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <utility>
#include <vector>

// MinGW kennt die Nummern nur als Namen ohne Inhalt
DEFINE_GUID(EIGEN_AUFZAEHLER, 0xBCDE0395, 0xE52F, 0x467C, 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E);
DEFINE_GUID(EIGEN_IAUFZAEHLER, 0xA95664D2, 0x9614, 0x4F35, 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6);
DEFINE_GUID(EIGEN_ILAUTSTAERKE, 0x5CDF2C82, 0x841E, 0x4546, 0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A);

// ---- Finger ----

// Windows nimmt einen liegenden Finger weg, wenn sich länger nichts rührt. Deshalb wird er aufgefrischt.
// Wine bricht bei diesen Aufrufen ab, dort bleibt nur die Maus.
static bool wine() { return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr; }
static bool beruehren(POINTER_FLAGS f, POINT p)
{
    static const bool da = !wine() && InitializeTouchInjection(1, TOUCH_FEEDBACK_DEFAULT);
    POINTER_TOUCH_INFO i = {};
    i.pointerInfo.pointerType = PT_TOUCH;
    i.pointerInfo.ptPixelLocation = p;
    i.pointerInfo.pointerFlags = f;
    i.touchMask = TOUCH_MASK_CONTACTAREA | TOUCH_MASK_PRESSURE;
    i.rcContact = { p.x - 2, p.y - 2, p.x + 2, p.y + 2 };
    i.pressure = 512;
    return da && InjectTouchInput(1, &i);
}

static bool maus(DWORD f, POINT p)
{
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int w = std::max(2, GetSystemMetrics(SM_CXVIRTUALSCREEN)), h = std::max(2, GetSystemMetrics(SM_CYVIRTUALSCREEN));
    INPUT i = {};
    i.type = INPUT_MOUSE;
    i.mi.dx = LONG(std::ceil((p.x - x) * 65536.0 / w)); // aufgerundet, Windows schneidet ab
    i.mi.dy = LONG(std::ceil((p.y - y) * 65536.0 / h));
    i.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | f;
    return SendInput(1, &i, sizeof i) == 1;
}

static bool tasten(std::initializer_list<WORD> v)
{
    std::vector<INPUT> i;
    const auto dazu = [&](WORD t, DWORD f) {
        INPUT e = {};
        e.type = INPUT_KEYBOARD;
        e.ki.wVk = t;
        const bool erweitert = t == VK_LWIN || (t >= VK_MEDIA_NEXT_TRACK && t <= VK_MEDIA_PLAY_PAUSE);
        e.ki.dwFlags = f | (erweitert ? KEYEVENTF_EXTENDEDKEY : 0);
        i.push_back(e);
    };
    for (const WORD t : v) dazu(t, 0);
    for (auto t = v.end(); t != v.begin();) dazu(*--t, KEYEVENTF_KEYUP);
    return SendInput(UINT(i.size()), i.data(), sizeof(INPUT)) == i.size();
}

static void taste(const std::string &t)
{
    if (t == "pause") tasten({ VK_MEDIA_PLAY_PAUSE });
    else if (t == "weiter") tasten({ VK_MEDIA_NEXT_TRACK });
    else if (t == "zurueck") tasten({ VK_MEDIA_PREV_TRACK });
    else if (t == "stopp") tasten({ VK_MEDIA_STOP });
    else if (t == "desktop") tasten({ VK_LWIN, 'D' });
    else if (t == "fenster") tasten({ VK_LWIN, VK_TAB });
    else if (t == "ausschnitt") tasten({ VK_LWIN, VK_SHIFT, 'S' });
    else if (t == "explorer") tasten({ VK_LWIN, 'E' });
    else if (t == "suche") tasten({ VK_LWIN, 'S' });
    else if (t == "taskmanager") tasten({ VK_CONTROL, VK_SHIFT, VK_ESCAPE });
    else if (t == "sperren") LockWorkStation();
    else if (t == "monitore_aus") {
        if (const HWND h = FindWindowW(L"SatinOS-Fenster", nullptr)) PostMessageW(h, WM_SYSCOMMAND, SC_MONITORPOWER, 2);
    }
}

// ---- Lautstärke ----

class Ton {
public:
    Ton() { CoCreateInstance(EIGEN_AUFZAEHLER, nullptr, CLSCTX_ALL, EIGEN_IAUFZAEHLER, reinterpret_cast<void **>(&alle)); }
    ~Ton() { if (alle) alle->Release(); }
    std::string stand()
    {
        std::string t;
        if (auto *l = regler(eRender)) {
            float v = 0;
            BOOL s = FALSE;
            if (SUCCEEDED(l->GetMasterVolumeLevelScalar(&v)) && SUCCEEDED(l->GetMute(&s))) t += "laut=" + std::to_string(std::lround(v * 100)) + "\nstumm=" + (s ? "1\n" : "0\n");
            l->Release();
        }
        if (auto *l = regler(eCapture)) {
            BOOL s = FALSE;
            if (SUCCEEDED(l->GetMute(&s))) t += std::string("mikro_stumm=") + (s ? "1\n" : "0\n");
            l->Release();
        }
        return t;
    }
    void laut(int w)
    {
        if (auto *l = regler(eRender)) l->SetMasterVolumeLevelScalar(float(std::clamp(w, 0, 100)) / 100, nullptr), l->Release();
    }
    void stumm(EDataFlow was, bool an)
    {
        if (auto *l = regler(was)) l->SetMute(an, nullptr), l->Release();
    }
private:
    IMMDeviceEnumerator *alle = nullptr;
    IAudioEndpointVolume *regler(EDataFlow was) // jedes Mal neu, das Standardgerät darf wechseln
    {
        IMMDevice *g = nullptr;
        void *l = nullptr;
        if (!alle || FAILED(alle->GetDefaultAudioEndpoint(was, eConsole, &g))) return nullptr;
        if (FAILED(g->Activate(EIGEN_ILAUTSTAERKE, CLSCTX_ALL, nullptr, &l))) l = nullptr;
        g->Release();
        return static_cast<IAudioEndpointVolume *>(l);
    }
};

// ---- Der Thread ----

Steuerung::Steuerung(std::function<void(const std::string &)> f) : ton(std::move(f)) { t = std::thread([this] { laufen(); }); }
Steuerung::~Steuerung()
{
    {
        std::lock_guard l(m);
        ende = true;
    }
    da.notify_one();
    t.join();
}
void Steuerung::finger(int was, bool maus, POINT p)
{
    {
        std::lock_guard l(m);
        if (was == BEWEGT && !liste.empty() && liste.back().was == BEWEGT) liste.back().p = p;
        else if (liste.size() < 64 || was == HOCH) liste.push_back({ was, maus, p, {}, {} });
    }
    da.notify_one();
}
void Steuerung::befehl(const std::string &name, const std::string &wert)
{
    {
        std::lock_guard l(m);
        if (liste.size() < 64) liste.push_back({ -1, false, {}, name, wert });
    }
    da.notify_one();
}
void Steuerung::ton_melden()
{
    std::lock_guard l(m);
    melden = true;
}

void Steuerung::laufen()
{
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    {
        Ton klang;
        std::string vorher;
        bool liegt = false, als_maus = false;
        POINT wo = {};
        ULONGLONG ton_zeit = 0;
        const auto los = [&](POINT p) {
            if (liegt) als_maus ? maus(MOUSEEVENTF_LEFTUP, p) : beruehren(POINTER_FLAG_UP, wo);
            liegt = false;
        };
        std::unique_lock l(m);
        while (!ende) {
            da.wait_for(l, std::chrono::milliseconds(liegt ? 40 : 200), [&] { return ende || !liste.empty(); });
            if (ende) break;
            const bool neu = !liste.empty(), jetzt = std::exchange(melden, false);
            Auftrag a;
            if (neu) a = liste.front(), liste.pop_front();
            l.unlock();
            if (a.was == RUNTER) {
                los(wo);
                wo = a.p;
                als_maus = a.maus || !beruehren(POINTER_FLAG_DOWN | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT, wo); // nimmt Windows keinen Finger an, dann die Maus
                liegt = !als_maus || maus(MOUSEEVENTF_LEFTDOWN, wo);
            } else if (a.was == HOCH) {
                los(a.p);
            } else if (!a.name.empty()) {
                const int z = atoi(a.wert.c_str());
                if (a.name == "laut") klang.laut(z);
                if (a.name == "stumm") klang.stumm(eRender, z);
                if (a.name == "mikro_stumm") klang.stumm(eCapture, z);
                if (a.name == "taste") taste(a.wert);
                ton_zeit = 0;
            } else if (liegt) { // bewegt oder aufgefrischt
                if (a.was == BEWEGT) wo = a.p;
                if (als_maus ? a.was == BEWEGT && !maus(0, wo) : !beruehren(POINTER_FLAG_UPDATE | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT, wo)) liegt = als_maus;
            }
            if (jetzt || GetTickCount64() - ton_zeit > 400) {
                ton_zeit = GetTickCount64();
                const std::string s = klang.stand();
                if (jetzt || s != vorher) ton(s);
                vorher = s;
            }
            l.lock();
        }
        l.unlock();
        los(wo);
    }
    if (com) CoUninitialize();
}

// Ein eigenes Fenster bekommt einen Finger und einen Mausklick und muss beide an der richtigen Stelle sehen
bool Steuerung::selbsttest(std::string &bericht)
{
    static std::atomic<int> s_finger, s_maus;
    static POINT s_f, s_m;
    WNDCLASSW k = {};
    k.hInstance = GetModuleHandleW(nullptr);
    k.lpszClassName = L"SatinOS-Probe";
    k.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        POINT p = { short(LOWORD(l)), short(HIWORD(l)) };
        if (m == WM_POINTERDOWN) { s_f = p, s_finger = 1; return 0; }
        if (m == WM_POINTERUP && s_finger == 1) { s_finger = 2; return 0; }
        if (m == WM_LBUTTONDOWN) ClientToScreen(h, &p), s_m = p, s_maus = 1;
        if (m == WM_LBUTTONUP && s_maus == 1) s_maus = 2;
        return DefWindowProcW(h, m, w, l);
    };
    RegisterClassW(&k);
    const HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, k.lpszClassName, L"", WS_POPUP | WS_VISIBLE, 100, 100, 400, 300, nullptr, nullptr, k.hInstance, nullptr);
    SetForegroundWindow(h);
    const auto warten = [](int ms) {
        MSG n;
        for (const ULONGLONG e = GetTickCount64() + ms; GetTickCount64() < e; Sleep(5)) while (PeekMessageW(&n, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&n);
    };
    warten(300);
    std::string t;
    bool gut = true;
    {
        Steuerung s([&](const std::string &n) { t = n; });
        s.finger(RUNTER, false, { 211, 222 });
        warten(700); // länger, als Windows einen ruhenden Finger duldet
        const bool noch = s_finger == 1;
        s.finger(HOCH, false, { 211, 222 });
        warten(400);
        const bool f = wine() || (noch && s_finger == 2 && labs(s_f.x - 211) <= 1 && labs(s_f.y - 222) <= 1);
        bericht += std::string("Finger: ") + (f ? "ok" : "FEHLER") + ", Stand " + std::to_string(s_finger) + " bei " + std::to_string(s_f.x) + ", " + std::to_string(s_f.y) + "\n";
        s_maus = 0; // ein Finger löst auch Mausmeldungen aus
        s.finger(RUNTER, true, { 333, 244 });
        s.finger(HOCH, true, { 333, 244 });
        warten(400);
        const bool g = s_maus == 2 && labs(s_m.x - 333) <= 1 && labs(s_m.y - 244) <= 1;
        bericht += std::string("Maus: ") + (g ? "ok" : "FEHLER") + ", Stand " + std::to_string(s_maus) + " bei " + std::to_string(s_m.x) + ", " + std::to_string(s_m.y) + "\n";
        gut = f && g;
    }
    bericht += "Ton: " + (t.empty() ? "kein Gerät\n" : t);
    DestroyWindow(h);
    return gut;
}
