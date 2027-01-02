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
        if (EnumDisplayDevicesW(i.szDevice, 0, &g, 0) && g.DeviceString[0] && !wcsstr(g.DeviceString, L"PnP")) m.name = g.DeviceString;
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
    DXGI_OUTDUPL_DESC b = {};
    if (ok) {
        n->dup->GetDesc(&b);
        n->drehung = b.Rotation;
        D3D11_TEXTURE2D_DESC t = {};
        t.Width = b.ModeDesc.Width;
        t.Height = b.ModeDesc.Height;
        t.MipLevels = t.ArraySize = t.SampleDesc.Count = 1;
        t.Format = b.ModeDesc.Format;
        t.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        // Die Größe der Textur steht immer ungedreht, die des Modus gedreht
        if (b.Rotation == DXGI_MODE_ROTATION_ROTATE90 || b.Rotation == DXGI_MODE_ROTATION_ROTATE270) {
            if (t.Width < t.Height) std::swap(t.Width, t.Height);
        }
        ok = SUCCEEDED(n->geraet->CreateTexture2D(&t, nullptr, &n->kopie)) && SUCCEEDED(n->geraet->CreateShaderResourceView(n->kopie, nullptr, &n->sicht));
        t.Width = BREIT;
        t.Height = HOCH;
        t.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        t.BindFlags = D3D11_BIND_RENDER_TARGET;
        ok = ok && SUCCEEDED(n->geraet->CreateTexture2D(&t, nullptr, &n->klein)) && SUCCEEDED(n->geraet->CreateRenderTargetView(n->klein, nullptr, &n->flaeche));
        t.BindFlags = 0;
        t.Usage = D3D11_USAGE_STAGING;
        t.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ok = ok && SUCCEEDED(n->geraet->CreateTexture2D(&t, nullptr, &n->lesbar));
    }
    if (ok) {
        // Die Bibliothek gehört seit Windows 8.1 zum System
        const HMODULE lib = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto uebersetzen = lib ? reinterpret_cast<pD3DCompile>(reinterpret_cast<void *>(GetProcAddress(lib, "D3DCompile"))) : nullptr;
        ID3DBlob *v = nullptr, *p = nullptr;
        ok = uebersetzen && SUCCEEDED(uebersetzen(SHADER, sizeof SHADER - 1, nullptr, nullptr, nullptr, "ecke", "vs_4_0", 0, 0, &v, nullptr)) &&
             SUCCEEDED(uebersetzen(SHADER, sizeof SHADER - 1, nullptr, nullptr, nullptr, "punkt", "ps_4_0", 0, 0, &p, nullptr)) &&
             SUCCEEDED(n->geraet->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &n->vs)) &&
             SUCCEEDED(n->geraet->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &n->ps));
        weg(v);
        weg(p);
        if (lib) FreeLibrary(lib);
        D3D11_SAMPLER_DESC s = {};
        s.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        D3D11_BUFFER_DESC z = {};
        z.ByteWidth = 16;
        z.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        ok = ok && SUCCEEDED(n->geraet->CreateSamplerState(&s, &n->abtaster)) && SUCCEEDED(n->geraet->CreateBuffer(&z, nullptr, &n->zahlen));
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
    return punkte && ((!nur_gdi && d3d_start()) || true);
}

RECT Aufnahme::ziel(Lage lage) const
{
    const int w = std::max<int>(1, m.r.right - m.r.left), h = std::max<int>(1, m.r.bottom - m.r.top);
    if (lage == STRECKEN) return { 0, 0, BREIT, HOCH };
    const double x = double(BREIT) / w, y = double(HOCH) / h, k = lage == FUELLEN ? std::max(x, y) : std::min(x, y);
    const int zw = int(std::lround(w * k)), zh = int(std::lround(h * k)), l = (BREIT - zw) / 2, o = (HOCH - zh) / 2;
    return { l, o, l + zw, o + zh };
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
                d->c->CopyResource(d->kopie, t);
                d->voll = true;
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
    const float schwarz[4] = { 0, 0, 0, 1 };
    const struct { float x, y; int drehung, egal; } zahlen = { 1.0f / float(z.right - z.left), 1.0f / float(z.bottom - z.top), int(d->drehung), 0 };
    const D3D11_VIEWPORT v = { float(z.left), float(z.top), float(z.right - z.left), float(z.bottom - z.top), 0, 1 };
    d->c->UpdateSubresource(d->zahlen, 0, nullptr, &zahlen, 0, 0);
    d->c->ClearRenderTargetView(d->flaeche, schwarz);
    d->c->OMSetRenderTargets(1, &d->flaeche, nullptr);
    d->c->RSSetViewports(1, &v);
    d->c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    d->c->VSSetShader(d->vs, nullptr, 0);
    d->c->PSSetShader(d->ps, nullptr, 0);
    d->c->PSSetShaderResources(0, 1, &d->sicht);
    d->c->PSSetSamplers(0, 1, &d->abtaster);
    d->c->PSSetConstantBuffers(0, 1, &d->zahlen);
    d->c->Draw(3, 0);
    d->c->CopyResource(d->lesbar, d->klein);
    D3D11_MAPPED_SUBRESOURCE k;
    if (FAILED(d->c->Map(d->lesbar, 0, D3D11_MAP_READ, 0, &k))) return FEHLER;
    for (int y = 0; y < HOCH; y++) memcpy(punkte + y * BREIT * 4, static_cast<uint8_t *>(k.pData) + y * k.RowPitch, BREIT * 4);
    d->c->Unmap(d->lesbar, 0);
    zeiger(lage);
    return NEU;
}

Aufnahme::Ergebnis Aufnahme::gdi_holen(Lage lage, int warten_ms)
{
    const HDC schirm = GetDC(nullptr);
    if (!schirm) return FEHLER;
    const RECT z = ziel(lage);
    if (lage == EINPASSEN) PatBlt(dc, 0, 0, BREIT, HOCH, BLACKNESS);
    const bool ok = StretchBlt(dc, z.left, z.top, z.right - z.left, z.bottom - z.top, schirm, m.r.left, m.r.top, m.r.right - m.r.left, m.r.bottom - m.r.top, SRCCOPY);
    ReleaseDC(nullptr, schirm);
    if (!ok) return FEHLER;
    GdiFlush();
    zeiger(lage);
    if (!erstes && vorher.size() == size_t(BREIT) * HOCH * 4 && !memcmp(vorher.data(), punkte, vorher.size())) {
        Sleep(DWORD(std::min(warten_ms, 15)));
        return NICHTS;
    }
    vorher.assign(punkte, punkte + size_t(BREIT) * HOCH * 4);
    return NEU;
}

Aufnahme::Ergebnis Aufnahme::holen(Lage lage, int warten_ms)
{
    if (lage != letzte) erstes = true;
    letzte = lage;
    const Ergebnis e = d ? d3d_holen(lage, warten_ms) : gdi_holen(lage, warten_ms);
    if (e == NEU) erstes = false;
    return e;
}
