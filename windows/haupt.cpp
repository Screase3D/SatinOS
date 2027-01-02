// Fenster und Symbol im Infobereich. Alles andere läuft in sitzung.cpp.
#include <winsock2.h>
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <objidl.h>
#include <shellapi.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using std::max;
using std::min;
#include <gdiplus.h>

#include "aufnahme.h"
#include "jpeg.h"
#include "krypto.h"
#include "sitzung.h"
#include "steuern.h"
#include "text.h"
#include "update.h"
#include "version.h"
#include "werte.h"
#include "zusatz.h"

using namespace Gdiplus;

constexpr UINT WM_STAND = WM_APP + 1, WM_SYMBOL = WM_APP + 2, WM_ZEIGEN = WM_APP + 3, WM_NEUSTART = WM_APP + 4;
constexpr int BREITE = 824, HOEHE = 528; // bei 96 dpi
constexpr const wchar_t *KLASSE = L"SatinOS-Fenster";

// Farben wie am Display, design/tokens.json
constexpr ARGB GRUND = 0xFF0A1118, KARTE = 0xFF141D26, RAND = 0xFF263440, TEXT = 0xFFF2F6F8, LEISE = 0xFF9DB0BC, ORANGE = 0xFFFF9A4D, BLAU = 0xFF6FB1FF, GRUEN = 0xFF54DDB0, DUNKEL = 0xFF0A1118;

static HWND s_fenster, s_feld;
static HFONT s_feldschrift;
static HBRUSH s_feldgrund;
static HICON s_symbol;
static double s_k = 1; // Pixel je Einheit
static int s_ueber = -1, s_gedrueckt = -1;
static bool s_autostart, s_feld_da, s_neustart;

struct Flaeche { RectF r; std::function<void()> tun; };
static std::vector<Flaeche> s_flaechen; // aus dem letzten Zeichnen

// ---- Mit Windows starten ----

constexpr const wchar_t *RUN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static std::wstring startbefehl()
{
    wchar_t p[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    return L"\"" + std::wstring(p) + L"\" --leise";
}
static bool autostart()
{
    wchar_t t[MAX_PATH + 16] = L"";
    DWORD n = sizeof t;
    return !RegGetValueW(HKEY_CURRENT_USER, RUN, L"SatinOS", RRF_RT_REG_SZ, nullptr, t, &n);
}
static void autostart_setzen(bool an)
{
    const std::wstring b = startbefehl();
    if (an) RegSetKeyValueW(HKEY_CURRENT_USER, RUN, L"SatinOS", REG_SZ, b.c_str(), DWORD((b.size() + 1) * 2));
    else RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, L"SatinOS");
    s_autostart = autostart();
}

// ---- Zusatzmonitor: fragen und umschalten dauert, deshalb nebenher ----

static std::mutex s_zusatz_m;
static Zusatz s_zusatz; // unter s_zusatz_m, ebenso der Hinweis
static std::wstring s_zusatz_hinweis;
static std::atomic<bool> s_zusatz_laeuft;

static void zusatz_tun(std::wstring (*was)())
{
    if (s_zusatz_laeuft.exchange(true)) return;
    std::thread([was] {
        const std::wstring hinweis = was ? was() : L"";
        const Zusatz z = zusatz_stand();
        {
            std::lock_guard l(s_zusatz_m);
            s_zusatz = z;
            if (was) s_zusatz_hinweis = hinweis;
        }
        s_zusatz_laeuft = false;
        PostMessageW(s_fenster, WM_STAND, 0, 0);
    }).detach();
}

// ---- Zeichnen ----

class Maler {
public:
    explicit Maler(Graphics &g) : g(g) {}
    Graphics &g;
    void rund(RectF r, float ecke, ARGB f, ARGB rand = 0)
    {
        GraphicsPath p;
        const float d = ecke * 2;
        p.AddArc(r.X, r.Y, d, d, 180, 90);
        p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
        p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
        p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
        p.CloseFigure();
        const SolidBrush b(f);
        g.FillPath(&b, &p);
        if (rand) {
            const Pen s(rand, 1);
            g.DrawPath(&s, &p);
        }
    }
    // Liefert die Höhe
    float text(const std::wstring &t, RectF r, float groesse, ARGB f, bool fett = false, StringAlignment lage = StringAlignmentNear, bool zeilen = true)
    {
        const FontFamily segoe(L"Segoe UI"), semi(L"Segoe UI Semibold");
        const bool da = fett && semi.IsAvailable();
        const Font s(da ? &semi : segoe.IsAvailable() ? &segoe : FontFamily::GenericSansSerif(), groesse, fett && !da ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat fm(StringFormat::GenericTypographic());
        fm.SetAlignment(lage);
        fm.SetTrimming(StringTrimmingEllipsisCharacter);
        if (!zeilen) fm.SetFormatFlags(fm.GetFormatFlags() | StringFormatFlagsNoWrap);
        const SolidBrush b(f);
        g.DrawString(t.c_str(), -1, &s, r, &fm, &b);
        RectF m;
        g.MeasureString(t.c_str(), -1, &s, r, &fm, &m);
        return m.Height;
    }
    void flaeche(RectF r, std::function<void()> tun) { s_flaechen.push_back({ r, std::move(tun) }); }
    bool ueber() const { return s_ueber == int(s_flaechen.size()); }
    void knopf(RectF r, const wchar_t *t, bool voll, std::function<void()> tun)
    {
        rund(r, r.Height / 2, voll ? (ueber() ? 0xFFFFAE70 : ORANGE) : ueber() ? 0xFF2C3B48 : 0xFF1F2C37);
        text(t, { r.X, r.Y + r.Height / 2 - 10, r.Width, 22 }, 14, voll ? DUNKEL : TEXT, true, StringAlignmentCenter, false);
        flaeche(r, std::move(tun));
    }
    void schalter(float x, float y, float breite, const wchar_t *t, bool an, std::function<void()> tun)
    {
        text(t, { x, y + 2, breite - 60, 22 }, 15, TEXT, false, StringAlignmentNear, false);
        const RectF r(x + breite - 46, y, 46, 26);
        rund(r, 13, an ? ORANGE : 0xFF33424E);
        const SolidBrush b(an ? DUNKEL : TEXT);
        g.FillEllipse(&b, r.X + (an ? 23.0f : 3.0f), r.Y + 3, 20.0f, 20.0f);
        flaeche({ x, y - 6, breite, 38 }, std::move(tun));
    }
};

static std::wstring feldtext()
{
    wchar_t t[128] = L"";
    GetWindowTextW(s_feld, t, 128);
    std::wstring z = t;
    while (!z.empty() && z.back() == ' ') z.pop_back();
    while (!z.empty() && z.front() == ' ') z.erase(0, 1);
    return z;
}

static void feld_zeigen(bool da, RectF r = {})
{
    if (da) SetWindowPos(s_feld, nullptr, int(r.X * s_k), int(r.Y * s_k), int(r.Width * s_k), int(r.Height * s_k), SWP_NOZORDER | SWP_NOACTIVATE);
    if (da != s_feld_da) ShowWindow(s_feld, da ? SW_SHOWNA : SW_HIDE);
    s_feld_da = da;
}

static void zeichnen(Graphics &g)
{
    const Zustand z = sitzung_stand();
    Maler m(g);
    s_flaechen.clear();
    const SolidBrush grund(GRUND);
    g.FillRectangle(&grund, 0, 0, BREITE, HOEHE);
    float x = 24;
    const float ganz = BREITE - 48, w = (ganz - 16) / 2;

    // Stand
    const bool da = z.lauf == Lauf::VERBUNDEN;
    const SolidBrush punkt(da ? GRUEN : z.lauf == Lauf::KOPPELT ? ORANGE : 0xFF51626F);
    g.FillEllipse(&punkt, x + 2, 35.0f, 12.0f, 12.0f);
    m.text(da ? z.usb ? L"Verbunden über USB" : L"Verbunden über WLAN" : z.lauf == Lauf::KOPPELT ? L"Kopplung läuft" : L"Kein Display verbunden", { x + 26, 24, ganz - 26, 34 }, 23, TEXT, true, StringAlignmentNear, false);
    std::wstring zeile = da ? L"SatinOS " + z.version : z.lauf == Lauf::KOPPELT ? L"" : L"Verbinde die Buchse „USB2.0“ des Displays mit diesem PC oder nutze WLAN.";
    if (!z.hinweis.empty()) zeile = z.hinweis;
    float y = 62 + m.text(zeile, { x + 26, 60, ganz - 26, 40 }, 14, z.hinweis.empty() ? LEISE : ORANGE) + 16;
    y = 104;

    // Links: Bildschirm, Steuern, Zusatzmonitor
    const float oben = y;
    m.rund({ x, y, w, 92 }, 18, KARTE, RAND);
    m.text(L"Bildschirm", { x + 20, y + 15, w - 40, 24 }, 16, TEXT, true);
    if (z.sendet) {
        wchar_t t[96];
        swprintf(t, 96, L"%d Bilder/s, %.1f MB/s%ls", z.bilder, z.kbyte / 1000.0, z.langsame_aufnahme ? L", langsame Aufnahme" : L"");
        m.text(z.monitor, { x + 20, y + 40, w - 40, 20 }, 14, BLAU, false, StringAlignmentNear, false);
        m.text(t, { x + 20, y + 60, w - 40, 20 }, 14, LEISE, false, StringAlignmentNear, false);
    } else {
        m.text(da ? L"Zum Übertragen am Display die App PC öffnen und auf „Bildschirm zeigen“ tippen." : L"Wird übertragen, sobald das Display verbunden ist und es anfordert.", { x + 20, y + 40, w - 40, 42 }, 14, LEISE);
    }
    y += 92 + 14;

    m.rund({ x, y, w, 100 }, 18, KARTE, RAND);
    m.schalter(x + 20, y + 16, w - 40, L"Display darf steuern", z.steuern, [z] { sitzung_steuern(!z.steuern); });
    m.text(L"Tippen im Bild, Lautstärke, Wiedergabe, Sperren. Gilt für jeden, der am Display steht.", { x + 20, y + 50, w - 40, 42 }, 14, LEISE);
    y += 100 + 14;

    Zusatz zu;
    std::wstring zh;
    {
        std::lock_guard l(s_zusatz_m);
        zu = s_zusatz;
        zh = s_zusatz_hinweis;
    }
    const float zhoch = HOEHE - 46 - y;
    m.rund({ x, y, w, zhoch }, 18, KARTE, RAND);
    m.text(L"Zusatzmonitor", { x + 20, y + 14, w - 40, 24 }, 16, TEXT, true);
    const RectF zt(x + 20, y + 38, w - 40, 42), zk(x + 20, y + zhoch - 50, w - 40, 36), zl(zk.X, zk.Y, zk.Width / 2 - 5, 36), zr(zk.X + zk.Width / 2 + 5, zk.Y, zk.Width / 2 - 5, 36);
    const auto ein = [] { zusatz_tun(zusatz_einschalten); };
    const auto aus = [] { zusatz_tun(zusatz_ausschalten); };
    if (s_zusatz_laeuft) {
        m.text(L"Einen Moment, Windows stellt die Monitore um.", zt, 14, LEISE);
    } else if (!zu.treiber) {
        m.text(L"Ein weiterer Monitor, den es nur auf dem Display gibt. Dafür ist ein freier Treiber nötig.", zt, 14, LEISE);
        m.knopf(zl, L"Treiber holen", false, [] { ShellExecuteW(s_fenster, L"open", ZUSATZ_SEITE, nullptr, nullptr, SW_SHOWNORMAL); });
        m.knopf(zr, L"Ist installiert", false, [] { zusatz_tun(nullptr); });
    } else if (!zu.an) {
        m.text(zh.empty() ? L"Ausgeschaltet. Der Treiber ist da." : zh, zt, 14, zh.empty() ? LEISE : ORANGE);
        m.knopf(zk, L"Einschalten", true, ein);
    } else {
        const std::wstring t = zu.passt ? L"Steht rechts neben deinen Monitoren. Am Display als Monitor wählen." : L"Läuft mit " + std::to_wstring(zu.breit) + L" x " + std::to_wstring(zu.hoch) + L". Am Display wirkt 1024 x 600 schärfer.";
        m.text(zh.empty() ? t : zh, zt, 14, zh.empty() ? LEISE : ORANGE);
        if (!zu.passt) m.knopf(zl, L"1024 x 600", true, ein);
        m.knopf(zu.passt ? zk : zr, L"Ausschalten", false, aus);
    }

    // Rechts: WLAN, Programm
    x += w + 16;
    y = oben;
    const float hoch = 200;
    m.rund({ x, y, w, hoch }, 18, KARTE, RAND);
    const float ix = x + 20, iw = w - 40;
    if (z.lauf == Lauf::KOPPELT) {
        m.text(z.zahl.empty() ? L"Suche das Display" : z.bestaetigt ? L"Jetzt am Display erlauben" : L"Steht am Display dieselbe Zahl?", { ix, y + 17, iw, 24 }, 16, TEXT, true);
        if (!z.zahl.empty()) m.text(z.zahl.substr(0, 3) + L" " + z.zahl.substr(3), { ix, y + 54, iw, 60 }, 44, ORANGE, true, StringAlignmentCenter, false);
        if (!z.zahl.empty() && !z.bestaetigt) {
            m.knopf({ ix, y + hoch - 58, iw / 2 - 5, 40 }, L"Ja, stimmt überein", true, [] { sitzung_antwort(true); });
            m.knopf({ ix + iw / 2 + 5, y + hoch - 58, iw / 2 - 5, 40 }, L"Abbrechen", false, [] { sitzung_antwort(false); });
        }
        feld_zeigen(false);
    } else {
        m.schalter(ix, y + 16, iw, L"Über WLAN verbinden", z.netz_an, [z] { sitzung_netz(!z.netz_an); });
        if (z.netz_an) {
            m.text(z.gekoppelt ? L"Gekoppelt. Ein Kabel hat Vorrang, es ist schneller." : L"Auch am Display in der App PC einschalten.", { ix, y + 52, iw, 20 }, 14, LEISE, false, StringAlignmentNear, false);
            m.rund({ ix, y + 82, iw, 40 }, 12, 0xFF0D151C, RAND);
            feld_zeigen(true, { ix + 14, y + 92, iw - 28, 21 });
            const float b = z.gekoppelt ? iw / 2 - 5 : iw;
            m.knopf({ ix, y + hoch - 58, b, 40 }, z.gekoppelt ? L"Neu koppeln" : L"Display suchen und koppeln", !z.gekoppelt, [] { sitzung_koppeln(feldtext()); });
            if (z.gekoppelt) m.knopf({ ix + iw / 2 + 5, y + hoch - 58, b, 40 }, L"Vergessen", false, [] { sitzung_vergessen(); });
        } else {
            m.text(L"Nur nötig, wenn kein USB-Kabel steckt. Die Verbindung ist verschlüsselt, das Display muss den PC einmal erlauben.", { ix, y + 52, iw, 60 }, 14, LEISE);
            feld_zeigen(false);
        }
    }
    y += hoch + 14;

    const Update u = update_stand();
    const float phoch = HOEHE - 46 - y;
    m.rund({ x, y, w, phoch }, 18, KARTE, RAND);
    m.schalter(ix, y + 16, iw, L"Mit Windows starten", s_autostart, [] { autostart_setzen(!s_autostart); });
    const std::wstring hier(VERSION, VERSION + sizeof VERSION - 1);
    m.text(u.lage == Update::NEU ? L"Version " + u.version + L" ist da" : L"Version " + hier, { ix, y + 60, iw, 22 }, 15, TEXT, false, StringAlignmentNear, false);
    m.text(u.lage == Update::SUCHT ? L"Sucht nach einer neuen Version" : u.lage == Update::LAEDT ? L"Lädt herunter, startet dann neu" : u.lage == Update::FEHLER ? u.fehler : u.lage == Update::NEU ? L"Installiert ist " + hier : L"Sucht einmal am Tag nach einer neuen.",
           { ix, y + 82, iw, 20 }, 14, u.lage == Update::FEHLER ? ORANGE : LEISE, false, StringAlignmentNear, false);
    const RectF uk(ix, y + phoch - 50, iw, 36);
    if (u.lage == Update::NEU) m.knopf(uk, L"Aktualisieren", true, [] { update_laden([] { PostMessageW(s_fenster, WM_NEUSTART, 0, 0); }); });
    else if (u.lage == Update::NICHTS || u.lage == Update::FEHLER) m.knopf(uk, L"Jetzt suchen", false, [] { update_suchen(); });

    m.text(L"Läuft geschlossen im Infobereich weiter.", { 28, HOEHE - 32, 400, 20 }, 12, 0xFF6C7F8C, false, StringAlignmentNear, false);
}

static void malen(HWND h)
{
    PAINTSTRUCT ps;
    const HDC dc = BeginPaint(h, &ps);
    RECT r;
    GetClientRect(h, &r);
    {
        Bitmap b(r.right, r.bottom, PixelFormat32bppRGB);
        Graphics g(&b);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.ScaleTransform(float(s_k), float(s_k));
        zeichnen(g);
        Graphics(dc).DrawImage(&b, 0, 0);
    }
    EndPaint(h, &ps);
}

static int treffer(LPARAM l)
{
    const float x = float(GET_X_LPARAM(l) / s_k), y = float(GET_Y_LPARAM(l) / s_k);
    for (size_t i = 0; i < s_flaechen.size(); i++) if (s_flaechen[i].r.Contains(x, y)) return int(i);
    return -1;
}

// ---- Infobereich ----

static UINT s_wieder_da; // der Explorer ist neu gestartet

static void symbol(DWORD was)
{
    const Zustand z = sitzung_stand();
    NOTIFYICONDATAW n = {};
    n.cbSize = sizeof n;
    n.hWnd = s_fenster;
    n.uID = 1;
    n.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    n.uCallbackMessage = WM_SYMBOL;
    n.hIcon = s_symbol;
    lstrcpynW(n.szTip, z.lauf == Lauf::VERBUNDEN ? z.sendet ? L"SatinOS: Bildschirm wird übertragen" : L"SatinOS: verbunden" : L"SatinOS: kein Display", 128);
    Shell_NotifyIconW(was, &n);
}

static void zeigen()
{
    zusatz_tun(nullptr); // vielleicht ist der Treiber inzwischen da
    ShowWindow(s_fenster, SW_SHOWNORMAL);
    SetForegroundWindow(s_fenster);
}

static void schriften()
{
    if (s_feldschrift) DeleteObject(s_feldschrift);
    s_feldschrift = CreateFontW(-int(15 * s_k), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SendMessageW(s_feld, WM_SETFONT, WPARAM(s_feldschrift), TRUE);
}

static LRESULT CALLBACK ablauf(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CREATE:
        s_fenster = h;
        s_k = GetDpiForWindow(h) / 96.0;
        s_feldgrund = CreateSolidBrush(RGB(0x0D, 0x15, 0x1C));
        s_feld = CreateWindowExW(0, L"EDIT", sitzung_stand().adresse.c_str(), WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, h, HMENU(1), nullptr, nullptr);
        SendMessageW(s_feld, EM_SETCUEBANNER, TRUE, LPARAM(L"Adresse des Displays, leer: suchen"));
        schriften();
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: malen(h); return 0;
    case WM_CTLCOLOREDIT:
        SetTextColor(HDC(w), RGB(0xF2, 0xF6, 0xF8));
        SetBkColor(HDC(w), RGB(0x0D, 0x15, 0x1C));
        return LRESULT(s_feldgrund);
    case WM_DPICHANGED: {
        const RECT *r = reinterpret_cast<RECT *>(l);
        s_k = HIWORD(w) / 96.0;
        schriften();
        s_feld_da = false;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        const int t = treffer(l);
        if (t != s_ueber) {
            s_ueber = t;
            InvalidateRect(h, nullptr, FALSE);
            TRACKMOUSEEVENT e = { sizeof e, TME_LEAVE, h, 0 };
            TrackMouseEvent(&e);
        }
        SetCursor(LoadCursorW(nullptr, t >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        s_ueber = -1;
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(h);
        s_gedrueckt = treffer(l);
        return 0;
    case WM_LBUTTONUP: {
        const int t = treffer(l);
        if (t >= 0 && t == s_gedrueckt) {
            const auto tun = s_flaechen[size_t(t)].tun; // zeichnen() baut die Liste neu
            tun();
            InvalidateRect(h, nullptr, FALSE);
        }
        s_gedrueckt = -1;
        return 0;
    }
    case WM_STAND: {
        static Lauf vorher = Lauf::SUCHT;
        static std::wstring adresse;
        static bool fragte, sendet;
        const Zustand z = sitzung_stand();
        if (z.adresse != adresse) SetWindowTextW(s_feld, (adresse = z.adresse).c_str());
        if (!fragte && !z.zahl.empty()) zeigen();
        fragte = !z.zahl.empty();
        if (z.lauf != vorher || z.sendet != sendet) symbol(NIM_MODIFY);
        vorher = z.lauf;
        sendet = z.sendet;
        if (IsWindowVisible(h)) InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_DISPLAYCHANGE:
        sitzung_monitore();
        zusatz_tun(nullptr);
        return 0;
    case WM_NEUSTART:
        s_neustart = true;
        DestroyWindow(h);
        return 0;
    case WM_ZEIGEN: zeigen(); return 0;
    case WM_SYMBOL:
        if (l == WM_LBUTTONUP) zeigen();
        if (l == WM_RBUTTONUP) {
            const HMENU k = CreatePopupMenu();
            AppendMenuW(k, MF_STRING, 1, L"Öffnen");
            AppendMenuW(k, MF_STRING, 2, L"Beenden");
            POINT p;
            GetCursorPos(&p);
            SetForegroundWindow(h);
            const int wahl = TrackPopupMenu(k, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, nullptr);
            DestroyMenu(k);
            if (wahl == 1) zeigen();
            if (wahl == 2) DestroyWindow(h);
        }
        return 0;
    case WM_CLOSE: ShowWindow(h, SW_HIDE); return 0;
    case WM_ENDSESSION:
        if (w) symbol(NIM_DELETE);
        return 0;
    case WM_DESTROY:
        symbol(NIM_DELETE);
        PostQuitMessage(0);
        return 0;
    }
    if (m == s_wieder_da && m) symbol(NIM_ADD);
    return DefWindowProcW(h, m, w, l);
}

// ---- Selbsttest für die Prüfung auf GitHub: SatinOS.exe --selbsttest bericht.txt ----

static int selbsttest(const wchar_t *datei)
{
    std::string b = "SatinOS " VERSION "\n";
    bool gut = Aufnahme::selbsttest(b);
    gut = update_selbsttest(b) && gut;
    gut = Steuerung::selbsttest(b) && gut;

    // Zwei Seiten koppeln sich und verstehen einander, ein verändertes Byte fällt auf
    Ecdh a, c;
    Wert32 x{}, y{};
    Gcm zu, auf;
    uint8_t geheim[300], klar[300], pruef[16], text[300];
    for (size_t i = 0; i < sizeof text; i++) text[i] = uint8_t(i * 7);
    bool k = a.gut && c.gut && a.gemeinsam(c.ich.data(), x) && c.gemeinsam(a.ich.data(), y) && x == y && zu.start(x) && auf.start(y);
    k = k && zu.zu(text, 2, text, 300, geheim, pruef) && auf.auf(text, 2, geheim, 300, pruef, klar) && !memcmp(klar, text, 300);
    k = k && zu.zu(text, 2, text, 300, geheim, pruef) && (geheim[5] ^= 1, !auf.auf(text, 2, geheim, 300, pruef, klar));
    k = k && entschuetzen(schuetzen({ 1, 2, 3 })) == std::vector<uint8_t>{ 1, 2, 3 };
    gut = gut && k;
    b += std::string("Verschlüsselung: ") + (k ? "ok" : "FEHLER") + "\n";

    werte_start();
    werte_lesen();
    Sleep(1100);
    const std::string w = werte_lesen();
    for (const char *n : { "cpu=", "ram=", "ram_gesamt=", "empfang=", "laufzeit=" }) if (w.find(n) == std::string::npos) gut = false, b += std::string("FEHLER, es fehlt ") + n + "\n";
    b += w;

    // Nur wo der Treiber für den Zusatzmonitor installiert ist: ein, messen, aus, wieder ein
    const bool zusatz = zusatz_stand().treiber;
    for (const bool an : { true, false, true }) {
        if (!zusatz) break;
        const std::wstring hinweis = an ? zusatz_einschalten() : zusatz_ausschalten();
        Sleep(2000);
        const Zusatz z = zusatz_stand();
        const bool ok = hinweis.empty() && z.treiber && z.an == an && z.passt == an;
        b += std::string("Zusatzmonitor ") + (an ? "ein: " : "aus: ") + (ok ? "ok, " : "FEHLER, ") + std::to_string(z.breit) + " x " + std::to_string(z.hoch) + " " + utf8(hinweis) + "\n";
        gut = gut && ok;
    }

    for (const Monitor &m : monitore()) {
        for (const bool gdi : { false, true }) {
            Aufnahme f;
            LARGE_INTEGER takt, t0, t1;
            QueryPerformanceFrequency(&takt);
            f.start(m, gdi);
            const Aufnahme::Ergebnis e = f.holen(EINPASSEN, 500);
            std::vector<uint8_t> j;
            QueryPerformanceCounter(&t0);
            jpeg_schreiben(f.bild(), BREIT, HOCH, BREIT * 4, 88, true, j);
            QueryPerformanceCounter(&t1);
            b += utf8(m.name) + (f.schnell() ? ", DXGI: " : ", GDI: ") + (e == Aufnahme::NEU ? "Bild" : e == Aufnahme::NICHTS ? "kein Bild" : "FEHLER") + ", JPEG " + std::to_string(j.size() / 1024) + " KB in " +
                 std::to_string((t1.QuadPart - t0.QuadPart) * 1000000 / takt.QuadPart) + " us\n";
            if (gdi && e != Aufnahme::NEU) gut = false;
            if (FILE *d = _wfopen((std::wstring(datei) + (gdi ? L".gdi.jpg" : L".dxgi.jpg")).c_str(), L"wb")) fwrite(j.data(), 1, j.size(), d), fclose(d);
        }
    }
    b += gut ? "alles ok\n" : "mit Fehlern\n";
    if (FILE *d = _wfopen(datei, L"wb")) fwrite(b.data(), 1, b.size(), d), fclose(d);
    return gut ? 0 : 1;
}

int WINAPI wWinMain(HINSTANCE ich, HINSTANCE, PWSTR, int)
{
    int n = 0;
    wchar_t **v = CommandLineToArgvW(GetCommandLineW(), &n);
    const bool leise = n > 1 && !wcscmp(v[1], L"--leise");
    if (n > 2 && !wcscmp(v[1], L"--selbsttest")) return selbsttest(v[2]);

    if (n > 1 && !wcscmp(v[1], L"--zusatz")) return zusatz_einrichten();
    update_aufraeumen(n > 2 && !wcscmp(v[1], L"--nach-update") ? wcstoul(v[2], nullptr, 10) : 0);

    CreateMutexW(nullptr, FALSE, L"SatinOS fuer Windows");
    if (GetLastError() == ERROR_ALREADY_EXISTS) { // läuft schon, dann dessen Fenster zeigen
        if (const HWND h = FindWindowW(KLASSE, nullptr)) {
            DWORD p = 0;
            GetWindowThreadProcessId(h, &p);
            AllowSetForegroundWindow(p);
            PostMessageW(h, WM_ZEIGEN, 0, 0);
        }
        return 0;
    }
    ULONG_PTR gdip = 0;
    const GdiplusStartupInput ein;
    GdiplusStartup(&gdip, &ein, nullptr);
    s_autostart = autostart();
    if (s_autostart) autostart_setzen(true); // falls die Datei inzwischen woanders liegt

    sitzung_start([] { if (s_fenster) PostMessageW(s_fenster, WM_STAND, 0, 0); });
    s_wieder_da = RegisterWindowMessageW(L"TaskbarCreated");
    s_symbol = HICON(LoadImageW(ich, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    WNDCLASSW k = {};
    k.lpfnWndProc = ablauf;
    k.hInstance = ich;
    k.hIcon = LoadIconW(ich, MAKEINTRESOURCEW(1));
    k.lpszClassName = KLASSE;
    RegisterClassW(&k);
    const DWORD art = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    const HWND h = CreateWindowExW(0, KLASSE, L"SatinOS", art, CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, nullptr, nullptr, ich, nullptr);
    const BOOL dunkel = TRUE;
    DwmSetWindowAttribute(h, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dunkel, sizeof dunkel);
    RECT r = { 0, 0, int(BREITE * s_k), int(HOEHE * s_k) };
    AdjustWindowRectExForDpi(&r, art, FALSE, 0, UINT(s_k * 96));
    SetWindowPos(h, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    symbol(NIM_ADD);
    PostMessageW(h, WM_STAND, 0, 0);
    if (!leise) zeigen();
    update_start([] { if (s_fenster) PostMessageW(s_fenster, WM_STAND, 0, 0); });

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    sitzung_stopp();
    if (s_neustart) update_neustart();
    ExitProcess(0);
}
