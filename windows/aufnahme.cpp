// Aufnahme über die Desktop Duplication API: Windows liefert das fertige Bild auf der Grafikkarte und sagt, wann sich etwas
// geändert hat. Ein kleiner Shader verkleinert es dort, erst das kleine Bild kommt in den Hauptspeicher. Geht das nicht
// (Fernzugriff, alte Treiber), wird mit GDI kopiert, das ist langsamer.
#include "aufnahme.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>

#include "zusatz.h"

std::vector<Monitor> monitore()
{
    std::vector<Monitor> v;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR h, HDC, LPRECT, LPARAM p) -> BOOL {
        auto &v = *reinterpret_cast<std::vector<Monitor> *>(p);
        MONITORINFOEXW i = {};
        i.cbSize = sizeof i;
        if (!GetMonitorInfoW(h, &i)) return TRUE;
        Monitor m = { h, i.rcMonitor, L"" };
        DISPLAY_DEVICEW g = {};
        g.cb = sizeof g;
        bool zusatz = false;
        for (DWORD n = 0; EnumDisplayDevicesW(nullptr, n, &g, 0); n++, g.cb = sizeof g) if (!wcscmp(g.DeviceName, i.szDevice)) zusatz = !wcscmp(g.DeviceString, ZUSATZ_TREIBER);
        g.cb = sizeof g;
        if (zusatz) m.name = L"Zusatzmonitor";
        else if (EnumDisplayDevicesW(i.szDevice, 0, &g, 0) && g.DeviceString[0] && !wcsstr(g.DeviceString, L"PnP")) m.name = g.DeviceString;
        else m.name = L"Monitor " + std::to_wstring(v.size() + 1);
        m.name += L", " + std::to_wstring(m.r.right - m.r.left) + L" x " + std::to_wstring(m.r.bottom - m.r.top);
        if (i.dwFlags & MONITORINFOF_PRIMARY) v.insert(v.begin(), m); // der Hauptmonitor zuerst
        else v.push_back(m);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&v));
    return v;
}

template <class T> static void weg(T *&p)
{
    if (p) p->Release();
    p = nullptr;
}

struct Aufnahme::D3D {
    ID3D11Device *geraet = nullptr;
    ID3D11DeviceContext *c = nullptr;
    IDXGIOutputDuplication *dup = nullptr;
    ID3D11Texture2D *kopie = nullptr, *klein = nullptr, *lesbar = nullptr;
    ID3D11ShaderResourceView *sicht = nullptr;
    ID3D11RenderTargetView *flaeche = nullptr;
    ID3D11VertexShader *vs = nullptr;
    ID3D11PixelShader *ps = nullptr;
    ID3D11SamplerState *abtaster = nullptr;
    ID3D11Buffer *zahlen = nullptr;
    DXGI_MODE_ROTATION drehung = DXGI_MODE_ROTATION_IDENTITY;
    bool voll = false; // kopie hat schon ein Bild
    bool einrichten(UINT breit, UINT hoch, DXGI_FORMAT art);
    bool verkleinern(const RECT &z, uint8_t *punkte, bool genau = false);
    ~D3D()
    {
        weg(zahlen), weg(abtaster), weg(ps), weg(vs), weg(flaeche), weg(sicht), weg(lesbar), weg(klein), weg(kopie), weg(dup), weg(c), weg(geraet);
    }
};

// Je Zielpunkt 16 Stellen mitteln. Mit der weichen Abtastung reicht das bis zu einem Achtel der Größe, also auch bei 8K.
static const char SHADER[] = R"(
cbuffer Z : register(b0) { float2 schritt; int drehung; int egal; };
Texture2D t : register(t0);
SamplerState s : register(s0);
struct V { float4 p : SV_Position; float2 uv : TEXCOORD; };
V ecke(uint i : SV_VertexID) { V v; v.uv = float2((i << 1) & 2, i & 2); v.p = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1); return v; }
float2 drehen(float2 a) { if (drehung == 2) return float2(a.y, 1 - a.x); if (drehung == 3) return 1 - a; if (drehung == 4) return float2(1 - a.y, a.x); return a; }
float4 punkt(V v) : SV_Target
{
    float3 f = 0;
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) f += t.SampleLevel(s, drehen(v.uv + (float2(x, y) - 1.5) / 4 * schritt), 0).rgb;
    return float4(f / 16, 1);
}
)";

// breit und hoch wie die Textur, also ungedreht
bool Aufnahme::D3D::einrichten(UINT breit, UINT hoch, DXGI_FORMAT art)
{
    D3D11_TEXTURE2D_DESC t = {};
    t.Width = breit;
    t.Height = hoch;
    t.MipLevels = t.ArraySize = t.SampleDesc.Count = 1;
    t.Format = art;
    t.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(geraet->CreateTexture2D(&t, nullptr, &kopie)) || FAILED(geraet->CreateShaderResourceView(kopie, nullptr, &sicht))) return false;
    t.Width = BREIT;
    t.Height = HOCH;
    t.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    t.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(geraet->CreateTexture2D(&t, nullptr, &klein)) || FAILED(geraet->CreateRenderTargetView(klein, nullptr, &flaeche))) return false;
    t.BindFlags = 0;
    t.Usage = D3D11_USAGE_STAGING;
    t.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(geraet->CreateTexture2D(&t, nullptr, &lesbar))) return false;

    const HMODULE lib = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); // gehört seit Windows 8.1 zum System
    const auto uebersetzen = lib ? reinterpret_cast<pD3DCompile>(reinterpret_cast<void *>(GetProcAddress(lib, "D3DCompile"))) : nullptr;
    ID3DBlob *v = nullptr, *p = nullptr;
    const bool ok = uebersetzen && SUCCEEDED(uebersetzen(SHADER, sizeof SHADER - 1, nullptr, nullptr, nullptr, "ecke", "vs_4_0", 0, 0, &v, nullptr)) &&
                    SUCCEEDED(uebersetzen(SHADER, sizeof SHADER - 1, nullptr, nullptr, nullptr, "punkt", "ps_4_0", 0, 0, &p, nullptr)) &&
                    SUCCEEDED(geraet->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs)) &&
                    SUCCEEDED(geraet->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps));
    weg(v);
    weg(p);
    if (lib) FreeLibrary(lib);
    D3D11_SAMPLER_DESC s = {};
    s.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    D3D11_BUFFER_DESC z = {};
    z.ByteWidth = 16;
    z.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return ok && SUCCEEDED(geraet->CreateSamplerState(&s, &abtaster)) && SUCCEEDED(geraet->CreateBuffer(&z, nullptr, &zahlen));
}

// kopie verkleinert nach punkte, z ist die Lage des ganzen Monitors im Bild. genau: gleich groß, nichts weichzeichnen
bool Aufnahme::D3D::verkleinern(const RECT &z, uint8_t *punkte, bool genau)
{
    const float schwarz[4] = { 0, 0, 0, 1 };
    const struct { float x, y; int drehung, egal; } w = { genau ? 0 : 1.0f / float(z.right - z.left), genau ? 0 : 1.0f / float(z.bottom - z.top), int(drehung), 0 };
    const D3D11_VIEWPORT v = { float(z.left), float(z.top), float(z.right - z.left), float(z.bottom - z.top), 0, 1 };
    c->UpdateSubresource(zahlen, 0, nullptr, &w, 0, 0);
    c->ClearRenderTargetView(flaeche, schwarz);
    c->OMSetRenderTargets(1, &flaeche, nullptr);
    c->RSSetViewports(1, &v);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(vs, nullptr, 0);
    c->PSSetShader(ps, nullptr, 0);
    c->PSSetShaderResources(0, 1, &sicht);
    c->PSSetSamplers(0, 1, &abtaster);
    c->PSSetConstantBuffers(0, 1, &zahlen);
    c->Draw(3, 0);
    c->CopyResource(lesbar, klein);
    D3D11_MAPPED_SUBRESOURCE k;
    if (FAILED(c->Map(lesbar, 0, D3D11_MAP_READ, 0, &k))) return false;
    for (int y = 0; y < HOCH; y++) memcpy(punkte + y * BREIT * 4, static_cast<uint8_t *>(k.pData) + y * k.RowPitch, BREIT * 4);
    c->Unmap(lesbar, 0);
    return true;
}

bool Aufnahme::d3d_start()
{
    IDXGIFactory1 *fabrik = nullptr;
    IDXGIAdapter1 *karte = nullptr;
    IDXGIOutput *ausgang = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&fabrik)))) return false;
    for (UINT i = 0; !ausgang && SUCCEEDED(fabrik->EnumAdapters1(i, &karte)); i++) {
        for (UINT k = 0; SUCCEEDED(karte->EnumOutputs(k, &ausgang)); k++) {
            DXGI_OUTPUT_DESC b;
            if (SUCCEEDED(ausgang->GetDesc(&b)) && b.Monitor == m.h) break;
            weg(ausgang);
        }
        if (!ausgang) weg(karte);
    }
    weg(fabrik);
    D3D *n = new D3D;
    IDXGIOutput1 *a1 = nullptr;
    bool ok = ausgang && SUCCEEDED(D3D11CreateDevice(karte, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &n->geraet, nullptr, &n->c)) &&
              SUCCEEDED(ausgang->QueryInterface(__uuidof(IDXGIOutput1), reinterpret_cast<void **>(&a1))) && SUCCEEDED(a1->DuplicateOutput(n->geraet, &n->dup));
    weg(a1);
    weg(ausgang);
    weg(karte);
    if (ok) {
        DXGI_OUTDUPL_DESC b = {};
        n->dup->GetDesc(&b);
        n->drehung = b.Rotation;
        const bool quer = b.Rotation == DXGI_MODE_ROTATION_ROTATE90 || b.Rotation == DXGI_MODE_ROTATION_ROTATE270;
        const UINT w = UINT(m.r.right - m.r.left), h = UINT(m.r.bottom - m.r.top); // gedreht, wie man es sieht. Die Textur ist es nicht.
        ok = n->einrichten(quer ? h : w, quer ? w : h, b.ModeDesc.Format);
    }
    if (!ok) {
        delete n;
        return false;
    }
    d = n;
    return true;
}

Aufnahme::Aufnahme()
{
    BITMAPINFO b = {};
    b.bmiHeader.biSize = sizeof b.bmiHeader;
    b.bmiHeader.biWidth = BREIT;
    b.bmiHeader.biHeight = -HOCH;
    b.bmiHeader.biPlanes = 1;
    b.bmiHeader.biBitCount = 32;
    dc = CreateCompatibleDC(nullptr);
    dib = CreateDIBSection(dc, &b, DIB_RGB_COLORS, reinterpret_cast<void **>(&punkte), nullptr, 0);
    SelectObject(dc, dib);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
}

Aufnahme::~Aufnahme()
{
    delete d;
    DeleteDC(dc);
    DeleteObject(dib);
}

bool Aufnahme::start(const Monitor &neu, bool nur_gdi)
{
    delete d;
    d = nullptr;
    m = neu;
    erstes = true;
    ecke = { (m.r.right - m.r.left - BREIT) / 2, (m.r.bottom - m.r.top - HOCH) / 2 }; // kleinere Monitore stehen damit in der Mitte
    maus = { -1, -1 };
    return punkte && ((!nur_gdi && d3d_start()) || true);
}

RECT Aufnahme::ziel(Lage lage) const
{
    const int w = std::max<int>(1, m.r.right - m.r.left), h = std::max<int>(1, m.r.bottom - m.r.top);
    if (lage == STRECKEN) return { 0, 0, BREIT, HOCH };
    if (lage == ORIGINAL) return { -ecke.x, -ecke.y, w - ecke.x, h - ecke.y };
    const double x = double(BREIT) / w, y = double(HOCH) / h, k = lage == FUELLEN ? std::max(x, y) : std::min(x, y);
    const int zw = int(std::lround(w * k)), zh = int(std::lround(h * k)), l = (BREIT - zw) / 2, o = (HOCH - zh) / 2;
    return { l, o, l + zw, o + zh };
}

// Nähert sich der Zeiger dem Rand des Ausschnitts, zieht er ihn mit. true: verschoben
bool Aufnahme::nachfuehren()
{
    constexpr int RAND = 120;
    POINT p;
    if (!GetCursorPos(&p) || (p.x == maus.x && p.y == maus.y)) return false;
    maus = p;
    if (fest || !PtInRect(&m.r, p)) return false;
    const POINT alt = ecke;
    const auto achse = [](LONG &e, int z, int sicht, int ganz) {
        if (ganz <= sicht) return;
        e = std::clamp<LONG>(std::clamp<LONG>(e, z - sicht + RAND, z - RAND), 0, ganz - sicht);
    };
    achse(ecke.x, p.x - m.r.left, BREIT, m.r.right - m.r.left);
    achse(ecke.y, p.y - m.r.top, HOCH, m.r.bottom - m.r.top);
    return ecke.x != alt.x || ecke.y != alt.y;
}

bool Abbildung::punkt(int x, int y, POINT &p) const
{
    const RECT &z = bild;
    const int w = monitor.right - monitor.left, h = monitor.bottom - monitor.top;
    if (w <= 0 || h <= 0) return false;
    const int px = int(std::floor((x + 0.5 - z.left) * w / (z.right - z.left))), py = int(std::floor((y + 0.5 - z.top) * h / (z.bottom - z.top)));
    p = { monitor.left + std::clamp(px, 0, w - 1), monitor.top + std::clamp(py, 0, h - 1) };
    return px >= 0 && px < w && py >= 0 && py < h;
}

// Der Mauszeiger fehlt in beiden Aufnahmen und wird verkleinert hineingezeichnet
void Aufnahme::zeiger(Lage lage)
{
    CURSORINFO c = {};
    c.cbSize = sizeof c;
    ICONINFO i;
    if (!GetCursorInfo(&c) || !(c.flags & CURSOR_SHOWING) || !PtInRect(&m.r, c.ptScreenPos)) return;
    const HICON kopie = CopyIcon(c.hCursor);
    if (!kopie) return;
    if (GetIconInfo(kopie, &i)) {
        BITMAP b = {};
        GetObjectW(i.hbmColor ? i.hbmColor : i.hbmMask, sizeof b, &b);
        const RECT z = ziel(lage);
        const double kx = double(z.right - z.left) / (m.r.right - m.r.left), ky = double(z.bottom - z.top) / (m.r.bottom - m.r.top);
        const double k = std::max(0.6, std::min(kx, ky)); // noch zu erkennen, auch wenn der Monitor viel größer ist
        const int w = b.bmWidth, h = i.hbmColor ? b.bmHeight : b.bmHeight / 2;
        DrawIconEx(dc, int(std::lround(z.left + (c.ptScreenPos.x - m.r.left) * kx - i.xHotspot * k)), int(std::lround(z.top + (c.ptScreenPos.y - m.r.top) * ky - i.yHotspot * k)),
                   kopie, std::max(1, int(w * k)), std::max(1, int(h * k)), 0, nullptr, DI_NORMAL);
        GdiFlush();
        if (i.hbmColor) DeleteObject(i.hbmColor);
        DeleteObject(i.hbmMask);
    }
    DestroyIcon(kopie);
}

Aufnahme::Ergebnis Aufnahme::d3d_holen(Lage lage, int warten_ms)
{
    DXGI_OUTDUPL_FRAME_INFO i = {};
    IDXGIResource *r = nullptr;
    const HRESULT e = d->dup->AcquireNextFrame(UINT(warten_ms), &i, &r);
    if (FAILED(e) && e != DXGI_ERROR_WAIT_TIMEOUT) return FEHLER; // Auflösung geändert, Spiel im Vollbild, Sperrbildschirm
    if (SUCCEEDED(e)) {
        if (i.LastPresentTime.QuadPart || !d->voll) {
            ID3D11Texture2D *t = nullptr;
            if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&t)))) {
                D3D11_TEXTURE2D_DESC da, soll;
                t->GetDesc(&da);
                d->kopie->GetDesc(&soll);
                if (da.Width == soll.Width && da.Height == soll.Height && da.Format == soll.Format) {
                    d->c->CopyResource(d->kopie, t);
                    d->voll = true;
                }
            }
            weg(t);
        }
        weg(r);
        d->dup->ReleaseFrame();
    } else if (!erstes) {
        return NICHTS;
    }
    if (!d->voll) return NICHTS;

    const RECT z = ziel(lage);
    if (!d->verkleinern(z, punkte, z.right - z.left == m.r.right - m.r.left && z.bottom - z.top == m.r.bottom - m.r.top)) return FEHLER;
    zeiger(lage);
    return NEU;
}

Aufnahme::Ergebnis Aufnahme::gdi_holen(Lage lage)
{
    const HDC schirm = GetDC(nullptr);
    if (!schirm) return FEHLER;
    const RECT z = ziel(lage);
    if (lage == EINPASSEN || lage == ORIGINAL) PatBlt(dc, 0, 0, BREIT, HOCH, BLACKNESS);
    const bool ok = StretchBlt(dc, z.left, z.top, z.right - z.left, z.bottom - z.top, schirm, m.r.left, m.r.top, m.r.right - m.r.left, m.r.bottom - m.r.top, SRCCOPY);
    ReleaseDC(nullptr, schirm);
    if (!ok) return FEHLER;
    GdiFlush();
    zeiger(lage);
    return NEU;
}

// Zählt geänderte Kacheln von 16 x 16 Punkten. false: alles gleich. Windows meldet auch dann Neues, wenn es nur dasselbe noch
// einmal gezeichnet hat oder der Unterschied beim Verkleinern verschwindet.
bool Aufnahme::vergleichen()
{
    constexpr size_t ZEILE = size_t(BREIT) * 4, KACHEL = 16 * 4;
    geaendert = 1;
    if (vorher.size() == ZEILE * HOCH) {
        int n = 0, alle = 0;
        for (int y = 0; y < HOCH; y += 16) for (size_t x = 0; x < ZEILE; x += KACHEL, alle++) {
            for (int i = y; i < std::min(y + 16, HOCH); i++) {
                const size_t p = size_t(i) * ZEILE + x;
                if (!memcmp(&vorher[p], punkte + p, KACHEL)) continue;
                n++;
                break;
            }
        }
        geaendert = double(n) / alle;
    }
    if (geaendert > 0) vorher.assign(punkte, punkte + ZEILE * HOCH);
    return geaendert > 0;
}

Aufnahme::Ergebnis Aufnahme::holen(Lage lage, int warten_ms)
{
    if (lage != letzte) erstes = true;
    if (lage == ORIGINAL && nachfuehren()) erstes = true;
    letzte = lage;
    const Ergebnis e = d ? d3d_holen(lage, warten_ms) : gdi_holen(lage);
    if (e == NEU && !vergleichen() && !erstes) {
        Sleep(DWORD(std::min(warten_ms, d ? 5 : 15)));
        return NICHTS;
    }
    if (e == NEU) erstes = false;
    return e;
}

// Ein gemaltes Bild durch denselben Weg schicken, auf dem Rechenwerk von Windows statt einer Grafikkarte
bool Aufnahme::selbsttest(std::string &bericht)
{
    bool alles = true;
    for (int dreh = 1; dreh <= 4; dreh++) {
        Aufnahme a;
        D3D *n = a.d = new D3D;
        const bool quer = dreh == 2 || dreh == 4;
        const int w = quer ? 1200 : 2048, h = quer ? 2048 : 1200; // so sieht man es, die Textur ist immer 2048 x 1200 oder umgekehrt
        const int tw = quer ? h : w, th = quer ? w : h;
        a.m.r = { 0, 0, w, h };
        n->drehung = DXGI_MODE_ROTATION(dreh);
        bool ok = SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &n->geraet, nullptr, &n->c)) &&
                  n->einrichten(UINT(tw), UINT(th), DXGI_FORMAT_B8G8R8A8_UNORM);
        if (ok) {
            // Zu sehen sein soll: links oben rot, rechts oben grün, links unten blau, rechts unten weiß
            std::vector<uint32_t> t(size_t(tw) * th);
            for (int y = 0; y < th; y++) for (int x = 0; x < tw; x++) {
                // Windows dreht die Textur im Uhrzeigersinn auf den Schirm
                const int sx = dreh == 1 ? x : dreh == 2 ? w - 1 - y : dreh == 3 ? w - 1 - x : y, sy = dreh == 1 ? y : dreh == 2 ? x : dreh == 3 ? h - 1 - y : h - 1 - x;
                t[size_t(y) * tw + x] = sy < h / 2 ? (sx < w / 2 ? 0xFFFF0000 : 0xFF00FF00) : (sx < w / 2 ? 0xFF0000FF : 0xFFFFFFFF);
            }
            n->c->UpdateSubresource(n->kopie, 0, nullptr, t.data(), UINT(tw) * 4, 0);
            const RECT z = a.ziel(EINPASSEN);
            ok = n->verkleinern(z, a.punkte);
            const auto punkt = [&](int x, int y) { return reinterpret_cast<const uint32_t *>(a.punkte)[y * BREIT + x] & 0xFFFFFF; };
            const int l = z.left + (z.right - z.left) / 4, r = z.left + (z.right - z.left) * 3 / 4, o = z.top + (z.bottom - z.top) / 4, u = z.top + (z.bottom - z.top) * 3 / 4;
            ok = ok && punkt(l, o) == 0xFF0000 && punkt(r, o) == 0x00FF00 && punkt(l, u) == 0x0000FF && punkt(r, u) == 0xFFFFFF && (!quer || !punkt(5, 300));
        }
        bericht += "verkleinern, Drehung " + std::to_string((dreh - 1) * 90) + ": " + (ok ? "ok" : "FEHLER") + "\n";
        alles = alles && ok;
    }
    return alles;
}
