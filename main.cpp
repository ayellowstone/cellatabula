// =====================================================================
//  Cella Tabula - Win32 (C++17, saf Win32 API)
//  - Notlar AES-256-GCM ile şifrelenir (anahtar: PBKDF2-SHA256)
//  - Vadesi gelen notlar için tepside bildirim + açılır hatırlatma
//  - .md dosyalarını içe/dışa aktarma, sürükle-bırak, Markdown önizleme
// =====================================================================
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WINVER
#define WINVER 0x0601
#endif
#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <richedit.h>
#include <uxtheme.h>
#include <bcrypt.h>
#include <dwmapi.h>
#include <wincrypt.h>
#include <wininet.h>

#include <string>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <functional>
#include <unordered_map>

#include "resource.h"
#include "formatters.h"

#ifndef BCRYPT_SUCCESS
#define BCRYPT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif


// ---------------------------------------------------------------------
//  Dil desteği: TR / EN / DE / IT / FR / ES / PT
//  Kaynak metinler Türkçedir; T() seçili dildeki karşılığını döndürür.
// ---------------------------------------------------------------------
enum { LNG_TR, LNG_EN, LNG_DE, LNG_IT, LNG_FR, LNG_ES, LNG_PT, LNG_COUNT };
static const wchar_t* LANG_NAMES[LNG_COUNT] = { L"Türkçe", L"English", L"Deutsch", L"Italiano", L"Français", L"Español", L"Português" };
static int g_lang = LNG_TR;
struct TrEntry { const wchar_t* s[LNG_COUNT]; };
static const TrEntry g_tr[] = {
#include "lang.inc"
};
static const wchar_t* T(const wchar_t* tr) {
    if (g_lang == LNG_TR || !tr) return tr;
    static std::unordered_map<std::wstring, size_t>* idx = nullptr;
    if (!idx) {
        idx = new std::unordered_map<std::wstring, size_t>();
        for (size_t i = 0; i < sizeof(g_tr) / sizeof(g_tr[0]); i++) (*idx)[g_tr[i].s[0]] = i;
    }
    auto it = idx->find(tr);
    if (it == idx->end()) return tr;
    const wchar_t* r = g_tr[it->second].s[g_lang];
    return (r && *r) ? r : tr;
}
// %1 ve %2 yer tutucularını doldurur
static std::wstring Fmt(const wchar_t* f, const std::wstring& a, const std::wstring& b = std::wstring()) {
    std::wstring r = f;
    size_t p = r.find(L"%1"); if (p != std::wstring::npos) r.replace(p, 2, a);
    p = r.find(L"%2"); if (p != std::wstring::npos) r.replace(p, 2, b);
    return r;
}
static int DetectLang() {
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_TURKISH:    return LNG_TR;
    case LANG_GERMAN:     return LNG_DE;
    case LANG_ITALIAN:    return LNG_IT;
    case LANG_FRENCH:     return LNG_FR;
    case LANG_SPANISH:    return LNG_ES;
    case LANG_PORTUGUESE: return LNG_PT;
    default:              return LNG_EN;
    }
}
static void LoadLang() {
    DWORD v = 0, sz = sizeof(v), type = 0;
    HKEY k;
    g_lang = DetectLang();
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\KisiselNotDefteri", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        if (RegQueryValueExW(k, L"Language", NULL, &type, (BYTE*)&v, &sz) == ERROR_SUCCESS && type == REG_DWORD && v < LNG_COUNT)
            g_lang = (int)v;
        RegCloseKey(k);
    }
}
static void SaveLang() {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\KisiselNotDefteri", 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        DWORD v = (DWORD)g_lang;
        RegSetValueExW(k, L"Language", 0, REG_DWORD, (const BYTE*)&v, sizeof(v));
        RegCloseKey(k);
    }
}

// ---------------------------------------------------------------------
//  Sabitler
// ---------------------------------------------------------------------
#define APP_NAME L"Cella Tabula"   // marka adı her dilde aynı
#define APP_VERSION_ROMAN L"I.II"    // sürüm Roma rakamıyla (dosya sürümü: 1.2)
static const wchar_t* CLASS_NAME = L"KisiselNotDefteriWnd";
static const wchar_t* REG_KEY    = L"Software\\KisiselNotDefteri";
static const wchar_t* RUN_KEY    = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* RUN_VALUE  = L"KisiselNotDefteri";
static const wchar_t* PROG_ID    = L"KisiselNotDefteri.md";

static const uint32_t KDF_ITERS   = 400000;
static const uint64_t FT_SECOND   = 10000000ULL;
static const uint64_t FT_MINUTE   = 60ULL * FT_SECOND;
static const DWORD    IDLE_LOCK_MS = 15 * 60 * 1000;   // 15 dk işlem yoksa kilitle

enum {
    IDC_SEARCH = 2001, IDC_LIST, IDC_BTNNEW, IDC_BTNDEL, IDC_LBLTITLE, IDC_TITLE,
    IDC_DUECHK, IDC_DUE, IDC_BTNPREV, IDC_BODY, IDC_PREVIEW, IDC_STATUS, IDC_BTNMARG, IDC_LBLDUE
};
enum {
    IDM_NEW = 3001, IDM_SAVE, IDM_IMPORT, IDM_EXPORT, IDM_EXPORTALL, IDM_EXPORTHTML, IDM_EXPORTPDF, IDM_LOCK, IDM_EXIT,
    IDM_DELETE, IDM_BOLD, IDM_ITALIC, IDM_SELALL, IDM_FIND, IDM_PREVIEW,
    IDM_CHPASS, IDM_AUTOSTART, IDM_ASSOC, IDM_OPENDIR, IDM_ABOUT, IDM_TRAY_OPEN, IDM_RECOVERY, IDM_NOPASS,
    IDM_PASTE, IDM_PASTEPLAIN, IDM_FMTJSON, IDM_FMTSQL, IDM_MADD, IDM_MTOGGLE, IDM_FINDDLG, IDM_FINDNEXT, IDM_FINDPREV, IDM_COPYRICH,
    IDM_LANG_BASE = 3200,  // 3200..3206 diller
    IDM_THEME_BASE = 3300, // 3300..3303 temalar
    IDM_KIND_BASE = 3400   // 3400..3404 not türü
};
enum { TIMER_CHECK = 1, TIMER_SAVE = 2, TIMER_FLASH = 3 };

#define WM_TRAY      (WM_APP + 1)
#define WM_APP_SHOW  (WM_APP + 2)

// ---------------------------------------------------------------------
//  Veri modeli ve global durum
// ---------------------------------------------------------------------
// Marginalia: notun bir yerini işaret eden kenar notu.
// quote/prefix/suffix boşlukları sadeleştirilmiş (NormWs) metin olarak saklanır.
struct Margin {
    uint32_t     id = 0;
    std::wstring quote, prefix, suffix, text;
    uint32_t     offset = 0;       // bulma ipucu: sadeleştirilmiş metindeki konum
    uint64_t     created = 0, modified = 0;
    bool         resolved = false;
};

struct Note {
    int          id = 0;
    std::wstring title, body;
    bool         hasDue = false;
    uint64_t     due = 0;          // UTC FILETIME
    bool         notified = false;
    uint64_t     created = 0, modified = 0;
    std::vector<Margin> margins;
    int          kind = 0;         // NK_* : notun türü
};
// Not türleri. Markdown varsayılandır; diğerleri önizlemede olduğu gibi gösterilir.
enum { NK_MD, NK_TXT, NK_HTML, NK_SQL, NK_JSON, NK_COUNT };
static std::wstring KindName(int k, bool menu = false) {
    switch (k) {
    case NK_TXT:  return menu ? T(L"&Düz metin") : T(L"Düz metin");
    case NK_HTML: return menu ? L"&HTML" : L"HTML";
    case NK_SQL:  return menu ? L"&SQL" : L"SQL";
    case NK_JSON: return menu ? L"&JSON" : L"JSON";
    }
    return menu ? L"&Markdown" : L"Markdown";
}
static const wchar_t* KindCode(int k) {
    static const wchar_t* c[NK_COUNT] = { L"md", L"txt", L"html", L"sql", L"json" };
    return k >= 0 && k < NK_COUNT ? c[k] : L"md";
}

static HINSTANCE g_hInst;
static HWND g_hFind = NULL;   // Bul penceresi (kalıcı olmayan)
static void ShowFindDialog();
static void CloseFindDialog();
static void ThemeFindDialog();
static void FindStep(bool back);
static HWND g_hwnd, g_hSearch, g_hList, g_hBtnNew, g_hBtnDel, g_hLblTitle, g_hTitle,
            g_hDueChk, g_hDue, g_hBtnPrev, g_hBody, g_hPrev, g_hStatus;
static HFONT g_fontUI, g_fontTitle, g_fontBody, g_fontHead;   // g_fontHead: Marginalia ile aynı Georgia italik
static HICON g_hIcon, g_hIconSm;
static HACCEL g_hAccel;
static HMENU g_hMenu;
static int g_dpi = 96;
static HWND g_hBtnMarg, g_hLblDue;
static bool g_marginsOn = true;      // sağ panel açık mı (kayıt defterinde saklanır)
static bool g_marginsPinned = false; // kenar notu olmayan notta da paneli göster (F7 ile açılınca)
static int g_listW = 0;            // not listesi genişliği (0: varsayılan)
static bool g_splitDrag = false;
static int g_splitX0 = 0, g_listW0 = 0;

static std::wstring g_dataDir, g_dataFile, g_bakFile;
static std::vector<Note> g_notes;
static int  g_nextId = 1, g_curId = -1;
static bool g_dirty = false, g_loading = false, g_rebuilding = false, g_preview = false;
static bool g_locked = false, g_exiting = false, g_inReminder = false, g_unlockOpen = false;
static bool g_trayHintShown = false, g_saveError = false;

struct KeyState {
    BYTE     dek[32];          // notları şifreleyen veri anahtarı
    BYTE     salt[16];         // şifre için tuz
    uint32_t iters = KDF_ITERS;
    BYTE     wrapPw[60];       // şifreyle sarılmış veri anahtarı
    bool     hasRec = false;
    BYTE     recSalt[16];      // kurtarma anahtarı için tuz
    BYTE     wrapRec[60];      // kurtarma anahtarıyla sarılmış veri anahtarı
    bool     noPw = false;     // şifresiz kullanım (anahtar Windows hesabına bağlı)
};
static KeyState g_ks;
static bool g_suspendSave = false;

static std::vector<int>          g_pending;         // hatırlatılacak not id'leri
static std::vector<std::wstring> g_pendingImports;  // kilit açılınca içe aktarılacak dosyalar

static NOTIFYICONDATAW g_nid;
static UINT g_msgTaskbarCreated;

struct LinkRange { LONG a, b; std::wstring url; };
static std::vector<LinkRange> g_links;
static LONG g_pvPos = 0;

static int S(int v) { return MulDiv(v, g_dpi, 96); }
// ---------------------------------------------------------------------
//  Tema: Sistem / Açık / Sepya / Koyu
//  Pencere, menü çubuğu, başlık çubuğu, liste, kutular, önizleme ve
//  Marginalia aynı paletten boyanır.
// ---------------------------------------------------------------------
enum { TH_SYSTEM, TH_LIGHT, TH_SEPIA, TH_DARK, TH_COUNT };
struct Palette {
    COLORREF bg, panel, ink, muted, line, edit, list, accent, late, due, hot;
    bool dark;
    const wchar_t* css;
};
// bg: pencere zemini, menü ve başlık çubuğu · panel: liste başlığı ve düğmeler · edit/list: kâğıt (önizlemeyle aynı)
static const Palette PAL_LIGHT = { RGB(243,240,232), RGB(236,232,222), RGB(31,30,29),   RGB(111,108,100), RGB(222,216,203),
                                   RGB(250,249,245), RGB(250,249,245), RGB(217,164,63), RGB(192,57,43),   RGB(40,96,176),  RGB(226,221,209), false, L"light" };
static const Palette PAL_SEPIA = { RGB(236,226,202), RGB(228,216,188), RGB(59,47,30),   RGB(138,118,88),  RGB(212,195,160),
                                   RGB(244,236,216), RGB(244,236,216), RGB(176,122,48), RGB(168,50,38),   RGB(29,74,168),  RGB(218,203,170), false, L"sepia" };
static const Palette PAL_DARK  = { RGB(22,21,20),    RGB(38,36,33),    RGB(232,226,214), RGB(158,150,138), RGB(56,52,47),
                                   RGB(28,27,25),    RGB(28,27,25),    RGB(217,164,63), RGB(224,108,92),  RGB(138,180,248), RGB(52,49,45),   true,  L"dark" };
static int g_themePref = TH_SYSTEM;
static Palette g_pal = PAL_LIGHT;
static HBRUSH g_brBg, g_brPanel, g_brEdit, g_brList, g_brHot, g_brLine;
static std::wstring g_statusText[3];
static RECT g_rcSearchBox, g_rcTitleBox, g_rcListBox, g_rcBodyBox, g_rcSideBox;

static bool SystemUsesDark() {
    DWORD v = 1, sz = sizeof(v);
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        RegQueryValueExW(k, L"AppsUseLightTheme", NULL, NULL, (BYTE*)&v, &sz);
        RegCloseKey(k);
    }
    return v == 0;
}
static DWORD WindowsBuild() {
    typedef LONG (WINAPI* PFN_RtlGetVersion)(OSVERSIONINFOW*);
    static DWORD build = 0;
    if (!build) {
        OSVERSIONINFOW vi = { sizeof(vi) };
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        PFN_RtlGetVersion f = nt ? (PFN_RtlGetVersion)(void*)GetProcAddress(nt, "RtlGetVersion") : nullptr;
        if (f && f(&vi) == 0) build = vi.dwBuildNumber;
        if (!build) build = 1;
    }
    return build;
}
// Açılır menüler ve kaydırma çubukları için Windows'un (belgelenmemiş) koyu mod anahtarı
static void SetAppDarkMode(bool dark) {
    if (WindowsBuild() < 18362) return;
    HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
    if (!ux) return;
    typedef int (WINAPI* PFN_SetPreferredAppMode)(int);
    typedef void (WINAPI* PFN_FlushMenuThemes)();
    PFN_SetPreferredAppMode spam = (PFN_SetPreferredAppMode)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    PFN_FlushMenuThemes flush = (PFN_FlushMenuThemes)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    if (spam) spam(dark ? 2 : 3);   // 2: ForceDark, 3: ForceLight
    if (flush) flush();
}
// Başlık çubuğu: koyu mod (Windows 10 20H1+) ve Windows 11'de zemin/yazı rengi
static void ThemeTitleBar(HWND h) {
    BOOL dark = g_pal.dark ? TRUE : FALSE;
    if (FAILED(DwmSetWindowAttribute(h, 20, &dark, sizeof(dark)))) DwmSetWindowAttribute(h, 19, &dark, sizeof(dark));
    COLORREF cap = g_pal.bg, txt = g_pal.ink;
    DwmSetWindowAttribute(h, 35, &cap, sizeof(cap));   // DWMWA_CAPTION_COLOR (Windows 11)
    DwmSetWindowAttribute(h, 36, &txt, sizeof(txt));   // DWMWA_TEXT_COLOR (Windows 11)
}
static int EffectiveTheme() {
    if (g_themePref == TH_SYSTEM) return SystemUsesDark() ? TH_DARK : TH_LIGHT;
    return g_themePref;
}
static void InitPalette() {
    int t = EffectiveTheme();
    g_pal = t == TH_DARK ? PAL_DARK : t == TH_SEPIA ? PAL_SEPIA : PAL_LIGHT;
    HBRUSH* brs[] = { &g_brBg, &g_brPanel, &g_brEdit, &g_brList, &g_brHot, &g_brLine };
    COLORREF cols[] = { g_pal.bg, g_pal.panel, g_pal.edit, g_pal.list, g_pal.hot, g_pal.line };
    for (int i = 0; i < 6; i++) { if (*brs[i]) DeleteObject(*brs[i]); *brs[i] = CreateSolidBrush(cols[i]); }
    SetAppDarkMode(g_pal.dark);
}
// Düğmeler ve kaydırma çubukları için Windows teması
static void ThemeControl(HWND h, bool explorerInLight) {
    if (!h) return;
    if (g_pal.dark) SetWindowTheme(h, L"DarkMode_Explorer", NULL);
    else if (explorerInLight) SetWindowTheme(h, L"Explorer", NULL);
    else SetWindowTheme(h, NULL, NULL);
}
// Diyaloglar (şifre, kenar notu, hakkında) aynı paleti kullanır
static INT_PTR DlgColor(UINT msg, WPARAM w) {
    HDC dc = (HDC)w;
    switch (msg) {
    case WM_CTLCOLORDLG:
        return (INT_PTR)g_brBg;
    case WM_CTLCOLORSTATIC:
        SetTextColor(dc, g_pal.ink); SetBkColor(dc, g_pal.bg);
        return (INT_PTR)g_brBg;
    case WM_CTLCOLOREDIT:
        SetTextColor(dc, g_pal.ink); SetBkColor(dc, g_pal.edit);
        return (INT_PTR)g_brEdit;
    case WM_CTLCOLORBTN:
        return (INT_PTR)g_brBg;
    }
    return 0;
}
static BOOL CALLBACK ThemeChildProc(HWND c, LPARAM) {
    wchar_t cls[32];
    GetClassNameW(c, cls, 32);
    if (!lstrcmpiW(cls, L"Button") || !lstrcmpiW(cls, L"Edit")) ThemeControl(c, false);
    return TRUE;
}
static void ThemeDialog(HWND d) {
    ThemeTitleBar(d);
    EnumChildWindows(d, ThemeChildProc, 0);
}


// ---------------------------------------------------------------------
//  Metin yardımcıları
// ---------------------------------------------------------------------
static std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}
static std::wstring FromCP(UINT cp, const char* p, size_t len, DWORD flags = 0) {
    if (len == 0) return std::wstring();
    int n = MultiByteToWideChar(cp, flags, p, (int)len, NULL, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(n, L'\0');
    MultiByteToWideChar(cp, flags, p, (int)len, &w[0], n);
    return w;
}
static std::wstring FromUtf8(const char* p, size_t len) { return FromCP(CP_UTF8, p, len); }

static std::wstring DecodeText(const std::vector<BYTE>& d) {
    if (d.size() >= 3 && d[0] == 0xEF && d[1] == 0xBB && d[2] == 0xBF)
        return FromUtf8((const char*)d.data() + 3, d.size() - 3);
    if (d.size() >= 2 && d[0] == 0xFF && d[1] == 0xFE)
        return std::wstring((const wchar_t*)(d.data() + 2), (d.size() - 2) / 2);
    if (d.size() >= 2 && d[0] == 0xFE && d[1] == 0xFF) {
        std::wstring w;
        for (size_t i = 2; i + 1 < d.size(); i += 2) w += (wchar_t)((d[i] << 8) | d[i + 1]);
        return w;
    }
    if (d.empty()) return std::wstring();
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char*)d.data(), (int)d.size(), NULL, 0) > 0)
        return FromUtf8((const char*)d.data(), d.size());
    return FromCP(CP_ACP, (const char*)d.data(), d.size());
}

static std::wstring NormalizeNewlines(const std::wstring& s) {
    std::wstring o; o.reserve(s.size() + s.size() / 20);
    for (size_t i = 0; i < s.size(); i++) {
        wchar_t c = s[i];
        if (c == L'\r') { o += L"\r\n"; if (i + 1 < s.size() && s[i + 1] == L'\n') i++; }
        else if (c == L'\n') o += L"\r\n";
        else if (c != 0) o += c;
    }
    return o;
}

static std::wstring Trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) a++;
    while (b > a && iswspace(s[b - 1])) b--;
    return s.substr(a, b - a);
}
static bool StartsWith(const std::wstring& s, const wchar_t* p) {
    size_t n = wcslen(p);
    return s.size() >= n && s.compare(0, n, p) == 0;
}
static std::wstring ToLowerTR(const std::wstring& s) {
    std::wstring r = s;
    if (!r.empty())
        LCMapStringEx(L"tr-TR", LCMAP_LOWERCASE, s.c_str(), (int)s.size(), &r[0], (int)r.size(), NULL, NULL, 0);
    return r;
}
static bool ContainsI(const std::wstring& hay, const std::wstring& needle) {
    if (needle.empty()) return true;
    if (hay.empty()) return false;
    return FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | LINGUISTIC_IGNORECASE,
                           hay.c_str(), (int)hay.size(), needle.c_str(), (int)needle.size(),
                           NULL, NULL, NULL, 0) >= 0;
}
static std::wstring GetText(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(n, L'\0');
    if (n > 0) { int got = GetWindowTextW(h, &s[0], n + 1); s.resize(got); }
    return s;
}
static void WipeString(std::wstring& s) {
    if (!s.empty()) SecureZeroMemory(&s[0], s.size() * sizeof(wchar_t));
    s.clear();
}
static std::wstring ExpandTabs(const std::wstring& s) {
    std::wstring o;
    for (wchar_t c : s) { if (c == L'\t') o += L"    "; else o += c; }
    return o;
}

// ---------------------------------------------------------------------
//  Zaman yardımcıları
// ---------------------------------------------------------------------
static uint64_t NowFT() {
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    return ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
}
static bool LocalSTToFT(SYSTEMTIME lst, uint64_t& out) {
    SYSTEMTIME ust;
    if (!TzSpecificLocalTimeToSystemTime(NULL, &lst, &ust)) ust = lst;
    FILETIME ft;
    if (!SystemTimeToFileTime(&ust, &ft)) return false;
    out = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return true;
}
static SYSTEMTIME FTToLocalST(uint64_t v) {
    FILETIME ft; ft.dwLowDateTime = (DWORD)v; ft.dwHighDateTime = (DWORD)(v >> 32);
    SYSTEMTIME ust, lst;
    FileTimeToSystemTime(&ft, &ust);
    if (!SystemTimeToTzSpecificLocalTime(NULL, &ust, &lst)) lst = ust;
    return lst;
}
static std::wstring FormatFT(uint64_t v) {
    SYSTEMTIME s = FTToLocalST(v);
    wchar_t b[64];
    swprintf(b, 64, L"%02d.%02d.%04d %02d:%02d", s.wDay, s.wMonth, s.wYear, s.wHour, s.wMinute);
    return b;
}
static std::wstring FormatISO(uint64_t v) {
    SYSTEMTIME s = FTToLocalST(v);
    wchar_t b[64];
    swprintf(b, 64, L"%04d-%02d-%02d %02d:%02d", s.wYear, s.wMonth, s.wDay, s.wHour, s.wMinute);
    return b;
}
static uint64_t RoundToMinute(uint64_t v) { return v - (v % FT_MINUTE); }

// "2026-11-20 14:30", "2026-11-20T14:30", "20.11.2026 14:30", yalnız tarih => 09:00
static bool ParseDate(const std::wstring& in, uint64_t& out) {
    std::wstring s = Trim(in);
    if (s.size() >= 2 && (s[0] == L'"' || s[0] == L'\'')) s = s.substr(1, s.size() - 2);
    int Y = 0, M = 0, D = 0, h = 9, mi = 0;
    const wchar_t* p = s.c_str();
    if (swscanf(p, L"%d-%d-%d", &Y, &M, &D) == 3 || swscanf(p, L"%d/%d/%d", &Y, &M, &D) == 3) {
    } else if (swscanf(p, L"%d.%d.%d", &D, &M, &Y) == 3) {
    } else return false;
    const wchar_t* t = wcspbrk(p, L" T");
    if (t) { int hh, mm; if (swscanf(t + 1, L"%d:%d", &hh, &mm) == 2) { h = hh; mi = mm; } }
    if (Y < 1601 || Y > 30000 || M < 1 || M > 12 || D < 1 || D > 31 || h < 0 || h > 23 || mi < 0 || mi > 59)
        return false;
    SYSTEMTIME st = {};
    st.wYear = (WORD)Y; st.wMonth = (WORD)M; st.wDay = (WORD)D; st.wHour = (WORD)h; st.wMinute = (WORD)mi;
    return LocalSTToFT(st, out);
}

// ---------------------------------------------------------------------
//  Dosya yardımcıları
// ---------------------------------------------------------------------
static bool ReadFileAll(const std::wstring& path, std::vector<BYTE>& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart < (256LL << 20);
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        DWORD rd = 0;
        ok = out.empty() || (ReadFile(h, out.data(), (DWORD)out.size(), &rd, NULL) && rd == out.size());
    }
    CloseHandle(h);
    return ok;
}
static bool WriteFileAll(const std::wstring& path, const void* data, size_t len) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = (len == 0) || (WriteFile(h, data, (DWORD)len, &wr, NULL) && wr == len);
    if (ok) FlushFileBuffers(h);
    CloseHandle(h);
    return ok != FALSE;
}
static bool FileExists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static std::wstring ExePath() {
    wchar_t b[MAX_PATH * 2]; GetModuleFileNameW(NULL, b, ARRAYSIZE(b)); return b;
}
static std::wstring DirOf(const std::wstring& p) {
    size_t i = p.find_last_of(L"\\/"); return i == std::wstring::npos ? L"." : p.substr(0, i);
}
static std::wstring FileStem(const std::wstring& p) {
    size_t i = p.find_last_of(L"\\/");
    std::wstring f = i == std::wstring::npos ? p : p.substr(i + 1);
    size_t d = f.find_last_of(L'.');
    return d == std::wstring::npos || d == 0 ? f : f.substr(0, d);
}
static std::wstring SanitizeFileName(const std::wstring& t) {
    std::wstring r;
    for (wchar_t c : t) r += (c < 32 || wcschr(L"<>:\"/\\|?*", c)) ? L'_' : c;
    r = Trim(r);
    while (!r.empty() && (r.back() == L'.' || r.back() == L' ')) r.pop_back();
    if (r.size() > 80) r.resize(80);
    if (r.empty()) r = L"not";
    return r;
}

// ---------------------------------------------------------------------
//  Kriptografi (Windows CNG / bcrypt)
// ---------------------------------------------------------------------
static bool RandomBytes(BYTE* p, ULONG n) {
    return BCRYPT_SUCCESS(BCryptGenRandom(NULL, p, n, BCRYPT_USE_SYSTEM_PREFERRED_RNG));
}
static bool DeriveKey(const std::wstring& pw, const BYTE* salt, ULONG saltLen, ULONG iters, BYTE* out32) {
    std::string u = ToUtf8(pw);
    if (u.empty()) return false;
    BCRYPT_ALG_HANDLE h = NULL;
    bool ok = false;
    if (BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&h, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG))) {
        ok = BCRYPT_SUCCESS(BCryptDeriveKeyPBKDF2(h, (PUCHAR)&u[0], (ULONG)u.size(), (PUCHAR)salt, saltLen,
                                                  iters, out32, 32, 0));
        BCryptCloseAlgorithmProvider(h, 0);
    }
    SecureZeroMemory(&u[0], u.size());
    return ok;
}
static bool AesGcm(bool enc, const BYTE* key, const BYTE* nonce, const BYTE* aad, ULONG aadLen,
                   const BYTE* in, ULONG len, BYTE* out, BYTE* tag) {
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_KEY_HANDLE k = NULL;
    bool ok = false;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, NULL, 0))) return false;
    if (BCRYPT_SUCCESS(BCryptSetProperty(alg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM,
                                         (ULONG)sizeof(BCRYPT_CHAIN_MODE_GCM), 0)) &&
        BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(alg, &k, NULL, 0, (PUCHAR)key, 32, 0))) {
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = (PUCHAR)nonce;  info.cbNonce = 12;
        info.pbAuthData = (PUCHAR)aad; info.cbAuthData = aadLen;
        info.pbTag = tag;              info.cbTag = 16;
        ULONG res = 0;
        NTSTATUS st = enc ? BCryptEncrypt(k, (PUCHAR)in, len, &info, NULL, 0, out, len, &res, 0)
                          : BCryptDecrypt(k, (PUCHAR)in, len, &info, NULL, 0, out, len, &res, 0);
        ok = BCRYPT_SUCCESS(st) && res == len;
        BCryptDestroyKey(k);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

// ---------------------------------------------------------------------
//  Serileştirme
//  Dosya: "KNDF" | ver(4) | iters(4) | salt(16) | nonce(12) | tag(16) | şifreli veri
//  İlk 28 bayt GCM için ek doğrulanmış veri (AAD) olarak kullanılır.
// ---------------------------------------------------------------------
struct Writer {
    std::vector<BYTE> b;
    void u8(BYTE v) { b.push_back(v); }
    void u32(uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((BYTE)(v >> (8 * i))); }
    void u64(uint64_t v) { for (int i = 0; i < 8; i++) b.push_back((BYTE)(v >> (8 * i))); }
    void str(const std::wstring& w) { std::string s = ToUtf8(w); u32((uint32_t)s.size()); b.insert(b.end(), s.begin(), s.end()); }
};
struct Reader {
    const BYTE* p; size_t n; size_t i = 0; bool ok = true;
    bool need(size_t k) { if (!ok || n - i < k) { ok = false; return false; } return true; }
    BYTE u8() { if (!need(1)) return 0; return p[i++]; }
    uint32_t u32() { if (!need(4)) return 0; uint32_t v = 0; for (int k = 0; k < 4; k++) v |= (uint32_t)p[i + k] << (8 * k); i += 4; return v; }
    uint64_t u64() { if (!need(8)) return 0; uint64_t v = 0; for (int k = 0; k < 8; k++) v |= (uint64_t)p[i + k] << (8 * k); i += 8; return v; }
    std::wstring str() { uint32_t L = u32(); if (!need(L)) return std::wstring(); std::wstring w = FromUtf8((const char*)p + i, L); i += L; return w; }
};

static std::vector<BYTE> Serialize() {
    Writer w;
    const char* mg = "KNDP"; w.b.insert(w.b.end(), mg, mg + 4);
    // 2: Marginalia, 3: not türü. Tür kullanılmıyorsa v2 yazılır ki eski sürümler de açabilsin.
    bool anyKind = false;
    for (const Note& n : g_notes) if (n.kind != NK_MD) anyKind = true;
    w.u32(anyKind ? 3 : 2);
    w.u32((uint32_t)g_notes.size());
    for (const Note& n : g_notes) {
        w.str(n.title); w.str(n.body);
        w.u8(n.hasDue ? 1 : 0); w.u64(n.due); w.u8(n.notified ? 1 : 0);
        w.u64(n.created); w.u64(n.modified);
        w.u32((uint32_t)n.margins.size());
        for (const Margin& m : n.margins) {
            w.str(m.quote); w.str(m.prefix); w.str(m.suffix); w.str(m.text);
            w.u32(m.id); w.u32(m.offset); w.u64(m.created); w.u64(m.modified); w.u8(m.resolved ? 1 : 0);
        }
        if (anyKind) w.u8((BYTE)n.kind);
    }
    return w.b;
}
static bool Deserialize(const std::vector<BYTE>& d, std::vector<Note>& out) {
    if (d.size() < 12 || memcmp(d.data(), "KNDP", 4) != 0) return false;
    Reader r{ d.data(), d.size() };
    r.i = 4;
    uint32_t ver = r.u32();
    if (ver < 1 || ver > 3) return false;
    uint32_t cnt = r.u32();
    if (cnt > d.size()) return false;
    for (uint32_t k = 0; k < cnt; k++) {
        Note n;
        n.title = r.str(); n.body = r.str();
        n.hasDue = r.u8() != 0; n.due = r.u64(); n.notified = r.u8() != 0;
        n.created = r.u64(); n.modified = r.u64();
        if (ver >= 2) {
            uint32_t mc = r.u32();
            if (mc > d.size()) return false;
            for (uint32_t q = 0; q < mc && r.ok; q++) {
                Margin m;
                m.quote = r.str(); m.prefix = r.str(); m.suffix = r.str(); m.text = r.str();
                m.id = r.u32(); m.offset = r.u32(); m.created = r.u64(); m.modified = r.u64(); m.resolved = r.u8() != 0;
                n.margins.push_back(m);
            }
        }
        if (ver >= 3) { n.kind = r.u8(); if (n.kind < 0 || n.kind >= NK_COUNT) n.kind = NK_MD; }
        if (!r.ok) return false;
        n.id = g_nextId++;
        out.push_back(n);
    }
    return r.ok;
}
static void PutU32(BYTE* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (BYTE)(v >> (8 * i)); }
static uint32_t GetU32(const BYTE* p) { uint32_t v = 0; for (int i = 0; i < 4; i++) v |= (uint32_t)p[i] << (8 * i); return v; }

// Dosya biçimi v2 (v1 dosyaları açılırken otomatik v2'ye geçirilir):
//   "KNDF" | ver(4)=2 | iters(4) | salt(16) | wrapPw(60) | flags(4) | recSalt(16) | wrapRec(60)   = 168 bayt başlık (AAD)
//   | nonce(12) | tag(16) | şifreli veri
// Notlar rastgele bir veri anahtarıyla şifrelenir. Bu anahtar iki kez saklanır:
// biri şifreden, biri kurtarma anahtarından türetilen anahtarla sarılarak.
static const size_t HDR2 = 168;
static const char* RC_ALPHA = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

static bool WrapKey(const BYTE* kek, const BYTE* dek, BYTE* out60) {
    BYTE tag[16];
    if (!RandomBytes(out60, 12)) return false;
    if (!AesGcm(true, kek, out60, (const BYTE*)"KNDW", 4, dek, 32, out60 + 12, tag)) return false;
    memcpy(out60 + 44, tag, 16);
    return true;
}
static bool UnwrapKey(const BYTE* kek, const BYTE* in60, BYTE* dek) {
    BYTE tag[16];
    memcpy(tag, in60 + 44, 16);
    return AesGcm(false, kek, in60, (const BYTE*)"KNDW", 4, in60 + 12, 32, dek, tag);
}

static std::wstring MakeRecoveryCode() {
    BYTE r[20];
    if (!RandomBytes(r, 20)) return std::wstring();
    std::wstring s;
    uint32_t buf = 0; int bits = 0, n = 0;
    for (int i = 0; i < 20; i++) {
        buf = (buf << 8) | r[i]; bits += 8;
        while (bits >= 5) {
            bits -= 5;
            s += (wchar_t)RC_ALPHA[(buf >> bits) & 31];
            if (++n % 4 == 0 && n < 32) s += L'-';
        }
    }
    SecureZeroMemory(r, 20);
    return s;
}
static std::wstring NormalizeRecovery(const std::wstring& in) {
    std::wstring o;
    for (wchar_t c : in) {
        if (c >= L'a' && c <= L'z') c = (wchar_t)(c - 32);
        if (c == L'O') c = L'0';
        if (c == L'I' || c == L'L') c = L'1';
        if (c == L'U') c = L'V';
        if (c < 128 && c != 0 && strchr(RC_ALPHA, (char)c)) o += c;
    }
    return o;
}

static bool SetPasswordWrap(KeyState& ks, const std::wstring& pw) {
    BYTE kek[32];
    bool ok = RandomBytes(ks.salt, 16) && DeriveKey(pw, ks.salt, 16, ks.iters, kek) && WrapKey(kek, ks.dek, ks.wrapPw);
    SecureZeroMemory(kek, 32);
    return ok;
}
static bool SetRecoveryWrap(KeyState& ks, const std::wstring& normCode) {
    BYTE kek[32];
    bool ok = RandomBytes(ks.recSalt, 16) && DeriveKey(normCode, ks.recSalt, 16, ks.iters, kek) && WrapKey(kek, ks.dek, ks.wrapRec);
    SecureZeroMemory(kek, 32);
    if (ok) ks.hasRec = true;
    return ok;
}
static bool SameKey(const BYTE* a, const BYTE* b) {
    BYTE diff = 0;
    for (int i = 0; i < 32; i++) diff |= (BYTE)(a[i] ^ b[i]);
    return diff == 0;
}
static bool CheckPassword(const std::wstring& pw) {
    BYTE kek[32], d[32];
    bool ok = DeriveKey(pw, g_ks.salt, 16, g_ks.iters, kek) && UnwrapKey(kek, g_ks.wrapPw, d) && SameKey(d, g_ks.dek);
    SecureZeroMemory(kek, 32); SecureZeroMemory(d, 32);
    return ok;
}
static bool CheckRecovery(const std::wstring& code) {
    if (!g_ks.hasRec) return false;
    std::wstring n = NormalizeRecovery(code);
    if (n.size() != 32) return false;
    BYTE kek[32], d[32];
    bool ok = DeriveKey(n, g_ks.recSalt, 16, g_ks.iters, kek) && UnwrapKey(kek, g_ks.wrapRec, d) && SameKey(d, g_ks.dek);
    SecureZeroMemory(kek, 32); SecureZeroMemory(d, 32);
    WipeString(n);
    return ok;
}

enum { LR_OK, LR_WRONG, LR_BAD, LR_NOREC };
static int DecryptBlob(const std::vector<BYTE>& f, const std::wstring& secret, bool recovery,
                       std::vector<Note>& notes, KeyState& out, bool& migrated, const BYTE* dekIn = nullptr) {
    migrated = false;
    if (f.size() < 12 || memcmp(f.data(), "KNDF", 4) != 0) return LR_BAD;
    uint32_t ver = GetU32(&f[4]), it = GetU32(&f[8]);
    if (it < 1000 || it > 50000000) return LR_BAD;
    KeyState k{};
    k.iters = it;
    std::vector<BYTE> pt;
    BYTE kek[32];
    if (ver == 1) {
        if (f.size() < 56) return LR_BAD;
        if (recovery) return LR_NOREC;
        if (dekIn) return LR_WRONG;
        memcpy(k.salt, &f[12], 16);
        if (!DeriveKey(secret, k.salt, 16, it, kek)) return LR_BAD;
        BYTE tag[16];
        memcpy(tag, &f[40], 16);
        size_t ctLen = f.size() - 56;
        pt.resize(ctLen ? ctLen : 1);
        if (!AesGcm(false, kek, &f[28], f.data(), 28, f.data() + 56, (ULONG)ctLen, pt.data(), tag)) {
            SecureZeroMemory(kek, 32);
            return LR_WRONG;
        }
        pt.resize(ctLen);
        // v2'ye geçiş: yeni veri anahtarı üret ve şifreden türetilen anahtarla sar
        bool ok = RandomBytes(k.dek, 32) && WrapKey(kek, k.dek, k.wrapPw);
        SecureZeroMemory(kek, 32);
        if (!ok) return LR_BAD;
        migrated = true;
    } else if (ver == 2) {
        if (f.size() < HDR2 + 28) return LR_BAD;
        memcpy(k.salt, &f[12], 16);
        memcpy(k.wrapPw, &f[28], 60);
        k.hasRec = (GetU32(&f[88]) & 1) != 0;
        k.noPw = (GetU32(&f[88]) & 2) != 0;
        memcpy(k.recSalt, &f[92], 16);
        memcpy(k.wrapRec, &f[108], 60);
        bool unwrapped;
        if (dekIn) {
            memcpy(k.dek, dekIn, 32);
            unwrapped = true;
        } else if (recovery) {
            if (!k.hasRec) return LR_NOREC;
            std::wstring code = NormalizeRecovery(secret);
            if (code.size() != 32) return LR_WRONG;
            if (!DeriveKey(code, k.recSalt, 16, it, kek)) return LR_BAD;
            WipeString(code);
            unwrapped = UnwrapKey(kek, k.wrapRec, k.dek);
        } else {
            if (!DeriveKey(secret, k.salt, 16, it, kek)) return LR_BAD;
            unwrapped = UnwrapKey(kek, k.wrapPw, k.dek);
        }
        SecureZeroMemory(kek, 32);
        if (!unwrapped) return LR_WRONG;
        BYTE tag[16];
        memcpy(tag, &f[HDR2 + 12], 16);
        size_t ctLen = f.size() - HDR2 - 28;
        pt.resize(ctLen ? ctLen : 1);
        if (!AesGcm(false, k.dek, &f[HDR2], f.data(), (ULONG)HDR2, f.data() + HDR2 + 28, (ULONG)ctLen, pt.data(), tag)) {
            SecureZeroMemory(&k, sizeof(k));
            return LR_BAD;   // anahtar doğru ama veri bozuk
        }
        pt.resize(ctLen);
    } else {
        return LR_BAD;
    }
    bool ok = Deserialize(pt, notes);
    if (!pt.empty()) SecureZeroMemory(pt.data(), pt.size());
    if (!ok) { SecureZeroMemory(&k, sizeof(k)); return LR_BAD; }
    out = k;
    SecureZeroMemory(&k, sizeof(k));
    return LR_OK;
}

static void UpdateStatus();
static std::wstring g_flashMsg;
static DWORD g_flashUntil = 0;

static bool SaveData() {
    if (g_suspendSave) return false;
    std::vector<BYTE> pt = Serialize();
    std::vector<BYTE> out(HDR2 + 28 + pt.size());
    memcpy(&out[0], "KNDF", 4);
    PutU32(&out[4], 2);
    PutU32(&out[8], g_ks.iters);
    memcpy(&out[12], g_ks.salt, 16);
    memcpy(&out[28], g_ks.wrapPw, 60);
    PutU32(&out[88], (g_ks.hasRec ? 1u : 0u) | (g_ks.noPw ? 2u : 0u));
    memcpy(&out[92], g_ks.recSalt, 16);
    memcpy(&out[108], g_ks.wrapRec, 60);
    BYTE tag[16];
    bool ok = RandomBytes(&out[HDR2], 12) &&
              AesGcm(true, g_ks.dek, &out[HDR2], out.data(), (ULONG)HDR2, pt.data(), (ULONG)pt.size(), &out[HDR2 + 28], tag);
    SecureZeroMemory(pt.data(), pt.size());
    if (ok) {
        memcpy(&out[HDR2 + 12], tag, 16);
        std::wstring tmp = g_dataFile + L".tmp";
        ok = WriteFileAll(tmp, out.data(), out.size());
        if (ok) {
            if (FileExists(g_dataFile)) CopyFileW(g_dataFile.c_str(), g_bakFile.c_str(), FALSE);
            ok = MoveFileExW(tmp.c_str(), g_dataFile.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
        }
    }
    if (!ok) {
        if (!g_saveError) {
            g_saveError = true;
            std::wstring m = T(L"Notlar kaydedilemedi!\n\nVeri dosyası: ") + g_dataFile;
            MessageBoxW(g_hwnd, m.c_str(), APP_NAME, MB_ICONERROR);
        }
    } else {
        g_saveError = false;
        g_dirty = false;
    }
    UpdateStatus();
    return ok;
}

// ---------------------------------------------------------------------
//  Şifresiz kullanım: veri anahtarı Windows hesabına bağlı (DPAPI) olarak
//  ayrı bir dosyada saklanır. Notlar diskte yine şifrelidir.
// ---------------------------------------------------------------------
static const char DPAPI_ENT[] = "KisiselNotDefteri-dpapi-v1";
static std::wstring KeyFilePath() { return g_dataDir + L"\\notlar.anahtar"; }

static bool SaveDpapiKey(const BYTE* dek) {
    DATA_BLOB in = { 32, (BYTE*)dek }, ent = { (DWORD)(sizeof(DPAPI_ENT) - 1), (BYTE*)DPAPI_ENT }, out = { 0, NULL };
    if (!CryptProtectData(&in, L"KisiselNotDefteri", &ent, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    bool ok = WriteFileAll(KeyFilePath(), out.pbData, out.cbData);
    LocalFree(out.pbData);
    return ok;
}
static bool LoadDpapiKey(BYTE* dek) {
    std::vector<BYTE> f;
    if (!ReadFileAll(KeyFilePath(), f) || f.empty()) return false;
    DATA_BLOB in = { (DWORD)f.size(), f.data() }, ent = { (DWORD)(sizeof(DPAPI_ENT) - 1), (BYTE*)DPAPI_ENT }, out = { 0, NULL };
    if (!CryptUnprotectData(&in, NULL, &ent, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    bool ok = out.cbData == 32;
    if (ok) memcpy(dek, out.pbData, 32);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return ok;
}
static void DeleteKeyFile() {
    std::wstring p = KeyFilePath();
    std::vector<BYTE> f;
    if (ReadFileAll(p, f) && !f.empty()) { std::vector<BYTE> z(f.size(), 0); WriteFileAll(p, z.data(), z.size()); }
    DeleteFileW(p.c_str());
}
// Şifreyi geçersiz kılar ve anahtarı Windows hesabına bağlar
static bool MakePasswordless(KeyState& ks) {
    BYTE rk[32];
    bool ok = RandomBytes(rk, 32) && WrapKey(rk, ks.dek, ks.wrapPw) && SaveDpapiKey(ks.dek);
    SecureZeroMemory(rk, 32);
    if (ok) ks.noPw = true;
    return ok;
}

// ---------------------------------------------------------------------
//  Şifre diyalogları
// ---------------------------------------------------------------------
struct PassDlgData {
    const wchar_t* title; const wchar_t* prompt;
    bool isNew; bool showForgot; bool plain;
    std::wstring result;
};

static INT_PTR CALLBACK PassDlgProc(HWND d, UINT m, WPARAM w, LPARAM l) {
    if (INT_PTR r = DlgColor(m, w)) return r;
    switch (m) {
    case WM_INITDIALOG: {
        PassDlgData* p = (PassDlgData*)l;
        SetWindowLongPtrW(d, DWLP_USER, l);
        SetWindowTextW(d, p->title);
        SetDlgItemTextW(d, IDC_PROMPT, p->prompt);
        SetDlgItemTextW(d, IDC_LABEL1, p->plain ? T(L"Anahtar:") : (p->isNew ? T(L"Yeni şifre:") : T(L"Şifre:")));
        if (p->isNew) SetDlgItemTextW(d, IDC_LABEL2, T(L"Şifre (tekrar):"));
        if (p->plain) SendDlgItemMessageW(d, IDC_PASS1, EM_SETPASSWORDCHAR, 0, 0);
        HWND fg = GetDlgItem(d, IDC_FORGOT);
        if (fg) { SetWindowTextW(fg, T(L"Şifremi unuttum")); ShowWindow(fg, p->showForgot ? SW_SHOW : SW_HIDE); }
        SetDlgItemTextW(d, IDOK, T(L"Tamam"));
        SetDlgItemTextW(d, IDCANCEL, T(L"İptal"));
        SendMessageW(d, WM_SETICON, ICON_BIG, (LPARAM)g_hIcon);
        SendMessageW(d, WM_SETICON, ICON_SMALL, (LPARAM)g_hIconSm);
        ThemeDialog(d);
        SetForegroundWindow(d);
        SetFocus(GetDlgItem(d, IDC_PASS1));
        return FALSE;
    }
    case WM_COMMAND:
        if (LOWORD(w) == IDOK) {
            PassDlgData* p = (PassDlgData*)GetWindowLongPtrW(d, DWLP_USER);
            std::wstring a = GetText(GetDlgItem(d, IDC_PASS1));
            if (p->isNew) {
                std::wstring b = GetText(GetDlgItem(d, IDC_PASS2));
                if (a.size() < 4) {
                    MessageBoxW(d, T(L"Şifre en az 4 karakter olmalıdır."), APP_NAME, MB_ICONWARNING);
                    WipeString(a); WipeString(b);
                    return TRUE;
                }
                if (a != b) {
                    MessageBoxW(d, T(L"Şifreler birbiriyle eşleşmiyor."), APP_NAME, MB_ICONWARNING);
                    SetDlgItemTextW(d, IDC_PASS2, L"");
                    SetFocus(GetDlgItem(d, IDC_PASS2));
                    WipeString(a); WipeString(b);
                    return TRUE;
                }
                WipeString(b);
            } else if (a.empty()) {
                return TRUE;
            }
            p->result = a;
            WipeString(a);
            SetDlgItemTextW(d, IDC_PASS1, L"");
            if (p->isNew) SetDlgItemTextW(d, IDC_PASS2, L"");
            EndDialog(d, IDOK);
            return TRUE;
        }
        if (LOWORD(w) == IDC_FORGOT) { EndDialog(d, IDC_FORGOT); return TRUE; }
        if (LOWORD(w) == IDCANCEL) { EndDialog(d, IDCANCEL); return TRUE; }
        break;
    }
    return FALSE;
}
// IDOK, IDCANCEL veya IDC_FORGOT döner
static INT_PTR AskPasswordEx(HWND owner, const wchar_t* title, const wchar_t* prompt, bool showForgot, std::wstring& out) {
    PassDlgData dd{ title, prompt, false, showForgot, false, std::wstring() };
    INT_PTR r = DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_UNLOCK), owner, PassDlgProc, (LPARAM)&dd);
    out = dd.result; WipeString(dd.result);
    return r;
}
static bool AskPassword(HWND owner, const wchar_t* title, const wchar_t* prompt, std::wstring& out) {
    return AskPasswordEx(owner, title, prompt, false, out) == IDOK;
}
static bool AskRecoveryCode(HWND owner, std::wstring& out) {
    PassDlgData dd{ T(L"Kurtarma anahtarı"),
                    T(L"Şifrenizi belirlerken size verilen kurtarma anahtarını girin.\n(Örnek biçim: ABCD-EFGH-JKMN-...)"),
                    false, false, true, std::wstring() };
    INT_PTR r = DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_UNLOCK), owner, PassDlgProc, (LPARAM)&dd);
    out = dd.result; WipeString(dd.result);
    return r == IDOK;
}
static bool AskNewPassword(HWND owner, const wchar_t* title, const wchar_t* prompt, std::wstring& out) {
    PassDlgData dd{ title, prompt, true, false, false, std::wstring() };
    INT_PTR r = DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_NEWPASS), owner, PassDlgProc, (LPARAM)&dd);
    out = dd.result; WipeString(dd.result);
    return r == IDOK;
}

// Kurtarma anahtarı doğrulandıktan sonra yeni şifre belirletir (ks.dek hazır olmalı)
static bool ResetPasswordWith(KeyState& ks, HWND owner) {
    std::wstring pw;
    for (;;) {
        if (AskNewPassword(owner, T(L"Yeni şifre"), T(L"Kurtarma anahtarı doğrulandı.\nŞimdi notlarınız için yeni bir şifre belirleyin."), pw)) break;
        if (MessageBoxW(owner, T(L"Yeni şifre belirlemeden devam edilemez. Vazgeçilsin mi?"), APP_NAME,
                        MB_YESNO | MB_ICONQUESTION) == IDYES) return false;
    }
    HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
    bool ok = SetPasswordWrap(ks, pw);
    SetCursor(c);
    WipeString(pw);
    if (!ok) MessageBoxW(owner, T(L"Yeni şifre kaydedilemedi."), APP_NAME, MB_ICONERROR);
    return ok;
}

static bool SaveData();

// Yeni kurtarma anahtarı üretir, kaydeder ve kullanıcıya bir kez gösterir
static bool CreateRecoveryKey(HWND owner) {
    std::wstring code = MakeRecoveryCode();
    if (code.empty()) return false;
    KeyState k = g_ks;
    HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
    std::wstring norm = NormalizeRecovery(code);
    bool ok = SetRecoveryWrap(k, norm);
    WipeString(norm);
    SetCursor(c);
    if (ok) {
        KeyState old = g_ks;
        g_ks = k;
        ok = SaveData();
        if (ok) CopyFileW(g_dataFile.c_str(), g_bakFile.c_str(), FALSE);
        else g_ks = old;
        SecureZeroMemory(&old, sizeof(old));
    }
    SecureZeroMemory(&k, sizeof(k));
    if (!ok) {
        MessageBoxW(owner, T(L"Kurtarma anahtarı oluşturulamadı."), APP_NAME, MB_ICONERROR);
        WipeString(code);
        return false;
    }
    std::wstring m = T(L"Kurtarma anahtarınız:\n\n        ") + code +
        T(L"\n\nBu anahtarı kâğıda yazın ya da güvenli bir yerde saklayın. Şifrenizi unutursanız "
        L"giriş ekranındaki \"Şifremi unuttum\" düğmesiyle bu anahtarı girip yeni şifre belirleyebilirsiniz.\n\n"
        L"Anahtar bir daha gösterilmeyecek. Kaybederseniz Ayarlar menüsünden yenisini oluşturabilirsiniz.\n\n"
        L"İpucu: Bu pencere açıkken Ctrl+C ile metni kopyalayabilirsiniz.");
    MessageBoxW(owner, m.c_str(), T(L"Kurtarma anahtarı"), MB_ICONINFORMATION | MB_SETFOREGROUND);
    WipeString(code);
    return true;
}

static bool PromptUnlockInMemory(HWND owner);

// ---------------------------------------------------------------------
//  Model yardımcıları
// ---------------------------------------------------------------------
static Note* FindNote(int id) {
    for (Note& n : g_notes) if (n.id == id) return &n;
    return nullptr;
}
static std::wstring DisplayTitle(const Note& n) {
    std::wstring t = Trim(n.title);
    return t.empty() ? T(L"(Başlıksız)") : t;
}

static void AddWelcomeNote() {
    static const wchar_t* titles[LNG_COUNT] = {
        L"Hoş geldiniz", L"Welcome", L"Willkommen", L"Benvenuto", L"Bienvenue", L"Bienvenido", L"Bem-vindo"
    };
    static const wchar_t* bodies[LNG_COUNT] = {
LR"(# Cella Tabula'ya hoş geldiniz

Bu not **Markdown** biçiminde yazıldı. Sağ üstteki **Önizleme** düğmesine (ya da *Ctrl+P*) basarak biçimlendirilmiş halini görebilirsiniz.

## Neler yapabilirsiniz?

- Notlarınız **AES-256** ile şifreli saklanır
- Bir nota *hatırlatma* tarihi koyun; vakti gelince bildirim alırsınız
- `.md` dosyalarını pencereye sürükleyip bırakarak içe aktarın
- Notlarınızı `.md` dosyası olarak dışa aktarın

## Kısayollar

1. **Ctrl+N** : Yeni not
2. **Ctrl+S** : Kaydet (otomatik kayıt da açıktır)
3. **Ctrl+O** / **Ctrl+E** : .md içe / dışa aktar
4. **Ctrl+B** / **Ctrl+I** : Kalın / italik
5. **Ctrl+L** : Kilitle

## Yapılacaklar

- [x] Uygulamayı kur
- [ ] İlk hatırlatmayı ekle

> İpucu: Pencereyi kapattığınızda uygulama sistem tepsisine iner. Hatırlatmalar çalışmaya devam eder.

---

Markdown hakkında bilgi: [Markdown rehberi](https://www.markdownguide.org/basic-syntax/)
)",
LR"(# Welcome to Cella Tabula

This note is written in **Markdown**. Press the **Preview** button at the top right (or *Ctrl+P*) to see it formatted.

## What can you do?

- Your notes are stored encrypted with **AES-256**
- Give a note a *reminder* date and get notified when it is due
- Import `.md` files by dragging them onto the window
- Export your notes as `.md` files

## Shortcuts

1. **Ctrl+N** : New note
2. **Ctrl+S** : Save (autosave is also on)
3. **Ctrl+O** / **Ctrl+E** : Import / export .md
4. **Ctrl+B** / **Ctrl+I** : Bold / italic
5. **Ctrl+L** : Lock

## To do

- [x] Install the app
- [ ] Add the first reminder

> Tip: When you close the window, the app moves to the system tray. Reminders keep working.

---

About Markdown: [Markdown guide](https://www.markdownguide.org/basic-syntax/)
)",
LR"(# Willkommen bei Cella Tabula

Diese Notiz ist in **Markdown** geschrieben. Klicken Sie oben rechts auf **Vorschau** (oder *Strg+P*), um sie formatiert zu sehen.

## Was können Sie tun?

- Ihre Notizen werden mit **AES-256** verschlüsselt gespeichert
- Geben Sie einer Notiz ein *Erinnerungsdatum* und werden Sie rechtzeitig benachrichtigt
- Importieren Sie `.md`-Dateien per Drag & Drop in das Fenster
- Exportieren Sie Ihre Notizen als `.md`-Dateien

## Tastenkürzel

1. **Strg+N** : Neue Notiz
2. **Strg+S** : Speichern (automatisches Speichern ist ebenfalls aktiv)
3. **Strg+O** / **Strg+E** : .md importieren / exportieren
4. **Strg+B** / **Strg+I** : Fett / kursiv
5. **Strg+L** : Sperren

## Aufgaben

- [x] App installieren
- [ ] Erste Erinnerung hinzufügen

> Tipp: Wenn Sie das Fenster schließen, wechselt die App in den Infobereich. Erinnerungen funktionieren weiter.

---

Mehr über Markdown: [Markdown-Anleitung](https://www.markdownguide.org/basic-syntax/)
)",
LR"(# Benvenuto in Cella Tabula

Questa nota è scritta in **Markdown**. Premi il pulsante **Anteprima** in alto a destra (o *Ctrl+P*) per vederla formattata.

## Cosa puoi fare?

- Le tue note sono salvate cifrate con **AES-256**
- Assegna a una nota una data di *promemoria* e ricevi un avviso alla scadenza
- Importa file `.md` trascinandoli nella finestra
- Esporta le tue note come file `.md`

## Scorciatoie

1. **Ctrl+N** : Nuova nota
2. **Ctrl+S** : Salva (è attivo anche il salvataggio automatico)
3. **Ctrl+O** / **Ctrl+E** : Importa / esporta .md
4. **Ctrl+B** / **Ctrl+I** : Grassetto / corsivo
5. **Ctrl+L** : Blocca

## Da fare

- [x] Installare l'app
- [ ] Aggiungere il primo promemoria

> Suggerimento: quando chiudi la finestra, l'app passa nell'area di notifica. I promemoria continuano a funzionare.

---

Informazioni su Markdown: [Guida a Markdown](https://www.markdownguide.org/basic-syntax/)
)",
LR"(# Bienvenue dans Cella Tabula

Cette note est écrite en **Markdown**. Cliquez sur **Aperçu** en haut à droite (ou *Ctrl+P*) pour la voir mise en forme.

## Que pouvez-vous faire ?

- Vos notes sont enregistrées chiffrées avec **AES-256**
- Donnez une date de *rappel* à une note et soyez averti à l'échéance
- Importez des fichiers `.md` en les faisant glisser dans la fenêtre
- Exportez vos notes en fichiers `.md`

## Raccourcis

1. **Ctrl+N** : Nouvelle note
2. **Ctrl+S** : Enregistrer (l'enregistrement automatique est aussi actif)
3. **Ctrl+O** / **Ctrl+E** : Importer / exporter un .md
4. **Ctrl+B** / **Ctrl+I** : Gras / italique
5. **Ctrl+L** : Verrouiller

## À faire

- [x] Installer l'application
- [ ] Ajouter le premier rappel

> Astuce : lorsque vous fermez la fenêtre, l'application passe dans la zone de notification. Les rappels continuent de fonctionner.

---

À propos de Markdown : [Guide Markdown](https://www.markdownguide.org/basic-syntax/)
)",
LR"(# Bienvenido a Cella Tabula

Esta nota está escrita en **Markdown**. Pulsa el botón **Vista previa** arriba a la derecha (o *Ctrl+P*) para verla con formato.

## ¿Qué puedes hacer?

- Tus notas se guardan cifradas con **AES-256**
- Pon una fecha de *recordatorio* a una nota y recibe un aviso cuando llegue
- Importa archivos `.md` arrastrándolos a la ventana
- Exporta tus notas como archivos `.md`

## Atajos

1. **Ctrl+N** : Nueva nota
2. **Ctrl+S** : Guardar (el guardado automático también está activo)
3. **Ctrl+O** / **Ctrl+E** : Importar / exportar .md
4. **Ctrl+B** / **Ctrl+I** : Negrita / cursiva
5. **Ctrl+L** : Bloquear

## Pendientes

- [x] Instalar la aplicación
- [ ] Añadir el primer recordatorio

> Consejo: al cerrar la ventana, la aplicación pasa al área de notificación. Los recordatorios siguen funcionando.

---

Sobre Markdown: [Guía de Markdown](https://www.markdownguide.org/basic-syntax/)
)",
LR"(# Bem-vindo ao Cella Tabula

Esta nota está escrita em **Markdown**. Clique no botão **Pré-visualizar** no canto superior direito (ou *Ctrl+P*) para a ver formatada.

## O que pode fazer?

- As suas notas são guardadas cifradas com **AES-256**
- Defina uma data de *lembrete* numa nota e receba um aviso quando chegar
- Importe ficheiros `.md` arrastando-os para a janela
- Exporte as suas notas como ficheiros `.md`

## Atalhos

1. **Ctrl+N** : Nova nota
2. **Ctrl+S** : Guardar (a gravação automática também está ativa)
3. **Ctrl+O** / **Ctrl+E** : Importar / exportar .md
4. **Ctrl+B** / **Ctrl+I** : Negrito / itálico
5. **Ctrl+L** : Bloquear

## Tarefas

- [x] Instalar a aplicação
- [ ] Adicionar o primeiro lembrete

> Dica: ao fechar a janela, a aplicação passa para a área de notificação. Os lembretes continuam a funcionar.

---

Sobre Markdown: [Guia de Markdown](https://www.markdownguide.org/basic-syntax/)
)"
    };
    Note n;
    n.id = g_nextId++;
    n.title = titles[g_lang];
    n.body = NormalizeNewlines(bodies[g_lang]);
    n.created = n.modified = NowFT();
    g_notes.insert(g_notes.begin(), n);
}

// ---------------------------------------------------------------------
//  Editör <-> model
// ---------------------------------------------------------------------
static uint64_t DefaultDue() {
    SYSTEMTIME st; GetLocalTime(&st);
    st.wMinute = 0; st.wSecond = 0; st.wMilliseconds = 0;
    uint64_t v = 0; LocalSTToFT(st, v);
    return v + 60 * FT_MINUTE;
}
static void ReadEditorDue(bool& has, uint64_t& due) {
    has = Button_GetCheck(g_hDueChk) == BST_CHECKED;
    SYSTEMTIME st;
    if (DateTime_GetSystemtime(g_hDue, &st) != GDT_VALID) GetLocalTime(&st);
    st.wSecond = 0; st.wMilliseconds = 0;
    due = 0;
    LocalSTToFT(st, due);
}
static void LoadEditorDue(const Note* n) {
    bool old = g_loading; g_loading = true;
    Button_SetCheck(g_hDueChk, n && n->hasDue ? BST_CHECKED : BST_UNCHECKED);
    SYSTEMTIME st = FTToLocalST(n && n->hasDue ? n->due : DefaultDue());
    st.wSecond = 0; st.wMilliseconds = 0;
    DateTime_SetSystemtime(g_hDue, GDT_VALID, &st);
    EnableWindow(g_hDue, n && n->hasDue);
    g_loading = old;
}

static void CommitCurrent() {
    Note* n = FindNote(g_curId);
    if (!n) return;
    std::wstring t = GetText(g_hTitle), b = GetText(g_hBody);
    bool has; uint64_t due;
    ReadEditorDue(has, due);
    bool changed = false;
    if (t != n->title) { n->title = t; changed = true; }
    if (b != n->body)  { n->body = b;  changed = true; }
    if (has != n->hasDue || (has && due != n->due)) {
        n->hasDue = has;
        if (has) n->due = due;
        n->notified = has && due <= NowFT();
        changed = true;
    }
    if (changed) { n->modified = NowFT(); g_dirty = true; }
}

static int FindListIndex(int id) {
    LVFINDINFOW fi = {};
    fi.flags = LVFI_PARAM; fi.lParam = id;
    return (int)SendMessageW(g_hList, LVM_FINDITEMW, (WPARAM)-1, (LPARAM)&fi);
}
// Başlık sütunu listeyi doldurur; hiç hatırlatma yoksa tarih sütunu gizlenir
static void SizeListColumns() {
    if (!g_hList) return;
    bool anyDue = false;
    for (const Note& n : g_notes) if (n.hasDue) { anyDue = true; break; }
    RECT lr; GetClientRect(g_hList, &lr);
    int colDue = anyDue ? S(118) : 0;
    ListView_SetColumnWidth(g_hList, 1, colDue);
    ListView_SetColumnWidth(g_hList, 0, std::max(S(60), (int)lr.right - colDue - S(2)));
}

static void UpdateListItem(const Note& n) {
    int idx = FindListIndex(n.id);
    if (idx < 0) return;
    std::wstring t = DisplayTitle(n), d = n.hasDue ? FormatFT(n.due) : L"";
    LVITEMW it = {};
    it.iSubItem = 0; it.pszText = (LPWSTR)t.c_str();
    SendMessageW(g_hList, LVM_SETITEMTEXTW, idx, (LPARAM)&it);
    it.iSubItem = 1; it.pszText = (LPWSTR)d.c_str();
    SendMessageW(g_hList, LVM_SETITEMTEXTW, idx, (LPARAM)&it);
    SizeListColumns();
}

static void RebuildList() {
    g_rebuilding = true;
    SendMessageW(g_hList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_hList);
    std::wstring f = Trim(GetText(g_hSearch));
    int idx = 0, sel = -1;
    for (const Note& n : g_notes) {
        if (!f.empty() && !ContainsI(n.title, f) && !ContainsI(n.body, f)) continue;
        std::wstring t = DisplayTitle(n), d = n.hasDue ? FormatFT(n.due) : L"";
        LVITEMW it = {};
        it.mask = LVIF_TEXT | LVIF_PARAM; it.iItem = idx; it.pszText = (LPWSTR)t.c_str(); it.lParam = n.id;
        SendMessageW(g_hList, LVM_INSERTITEMW, 0, (LPARAM)&it);
        LVITEMW st = {};
        st.iSubItem = 1; st.pszText = (LPWSTR)d.c_str();
        SendMessageW(g_hList, LVM_SETITEMTEXTW, idx, (LPARAM)&st);
        if (n.id == g_curId) sel = idx;
        idx++;
    }
    if (sel >= 0) {
        ListView_SetItemState(g_hList, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(g_hList, sel, FALSE);
    }
    SendMessageW(g_hList, WM_SETREDRAW, TRUE, 0);
    SizeListColumns();
    InvalidateRect(g_hList, NULL, TRUE);
    g_rebuilding = false;
}

static void RenderPreview();
static void PreviewRefresh();
static void Layout();

static void LoadNote(int id) {
    g_loading = true;
    g_curId = id;
    Note* n = FindNote(id);
    SetWindowTextW(g_hTitle, n ? n->title.c_str() : L"");
    SetWindowTextW(g_hBody, n ? NormalizeNewlines(n->body).c_str() : L"");
    SendMessageW(g_hBody, EM_SETSEL, 0, 0);
    SendMessageW(g_hBody, EM_SCROLLCARET, 0, 0);
    LoadEditorDue(n);
    BOOL en = n != nullptr;
    EnableWindow(g_hTitle, en); EnableWindow(g_hBody, en); EnableWindow(g_hDueChk, en);
    EnableWindow(g_hBtnDel, en); EnableWindow(g_hBtnPrev, en);
    if (!en) EnableWindow(g_hDue, FALSE);
    g_loading = false;
    g_marginsPinned = false;
    if (g_hwnd) Layout();
    PreviewRefresh();
    UpdateStatus();   // durum çubuğunda notun türü
}

static void SelectNoteInList(int id) {
    int idx = FindListIndex(id);
    if (idx < 0 && GetWindowTextLengthW(g_hSearch) > 0) {
        SetWindowTextW(g_hSearch, L"");   // EN_CHANGE -> RebuildList
        idx = FindListIndex(id);
    }
    if (idx >= 0) {
        g_rebuilding = true;
        ListView_SetItemState(g_hList, -1, 0, LVIS_SELECTED);
        ListView_SetItemState(g_hList, idx, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(g_hList, idx, FALSE);
        g_rebuilding = false;
    }
}
static void OpenNote(int id) {
    if (id != g_curId) { CommitCurrent(); LoadNote(id); }
    SelectNoteInList(id);
}

static void MarkDirty() {
    g_dirty = true;
    SetTimer(g_hwnd, TIMER_SAVE, 1500, NULL);
    UpdateStatus();
}

static void SetPreview(bool on);

static int NewNote(const std::wstring& title, const std::wstring& body, bool hasDue, uint64_t due, int kind = NK_MD) {
    CommitCurrent();
    Note n;
    n.id = g_nextId++;
    n.title = title; n.body = body; n.kind = kind;
    n.created = n.modified = NowFT();
    n.hasDue = hasDue; n.due = hasDue ? RoundToMinute(due) : 0;
    n.notified = hasDue && n.due <= NowFT();
    g_notes.insert(g_notes.begin(), n);
    if (GetWindowTextLengthW(g_hSearch) > 0) SetWindowTextW(g_hSearch, L"");
    LoadNote(n.id);
    RebuildList();
    MarkDirty();
    return n.id;
}

static void DeleteCurrent() {
    Note* n = FindNote(g_curId);
    if (!n) return;
    std::wstring m = Fmt(T(L"\"%1\" notu kalıcı olarak silinsin mi?"), DisplayTitle(*n));
    if (MessageBoxW(g_hwnd, m.c_str(), APP_NAME, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
    size_t i = 0;
    while (i < g_notes.size() && g_notes[i].id != g_curId) i++;
    g_notes.erase(g_notes.begin() + i);
    g_pending.erase(std::remove(g_pending.begin(), g_pending.end(), g_curId), g_pending.end());
    int next = -1;
    if (!g_notes.empty()) next = g_notes[std::min(i, g_notes.size() - 1)].id;
    g_curId = -1;
    LoadNote(next);
    RebuildList();
    MarkDirty();
}

// ---------------------------------------------------------------------
//  Markdown içe / dışa aktarma
// ---------------------------------------------------------------------
static void ParseFrontMatter(std::wstring& body, std::wstring& title, bool& has, uint64_t& due) {
    size_t e1 = body.find(L"\r\n");
    if (e1 == std::wstring::npos || Trim(body.substr(0, e1)) != L"---") return;
    size_t pos = e1 + 2;
    std::vector<std::wstring> lines;
    for (int guard = 0; guard < 200; guard++) {
        size_t e = body.find(L"\r\n", pos);
        std::wstring ln = body.substr(pos, e == std::wstring::npos ? std::wstring::npos : e - pos);
        std::wstring tl = Trim(ln);
        if (tl == L"---" || tl == L"...") {
            size_t after = e == std::wstring::npos ? body.size() : e + 2;
            for (const std::wstring& l : lines) {
                size_t c = l.find(L':');
                if (c == std::wstring::npos) continue;
                std::wstring key = ToLowerTR(Trim(l.substr(0, c)));
                std::wstring val = Trim(l.substr(c + 1));
                if (val.size() >= 2 && (val[0] == L'"' || val[0] == L'\'') && val.back() == val[0])
                    val = val.substr(1, val.size() - 2);
                if (key == L"title" || key == L"baslik" || key == L"başlık") title = val;
                else if (key == L"due" || key == L"vade" || key == L"hatirlat" || key == L"hatırlat" ||
                         key == L"hatirlatma" || key == L"hatırlatma" || key == L"reminder") {
                    uint64_t v; if (ParseDate(val, v)) { has = true; due = v; }
                }
            }
            body.erase(0, after);
            while (StartsWith(body, L"\r\n")) body.erase(0, 2);
            return;
        }
        lines.push_back(ln);
        if (e == std::wstring::npos) return;
        pos = e + 2;
    }
}

static bool ImportFile(const std::wstring& path) {
    std::vector<BYTE> d;
    if (!ReadFileAll(path, d)) {
        std::wstring m = T(L"Dosya okunamadı:\n") + path;
        MessageBoxW(g_hwnd, m.c_str(), APP_NAME, MB_ICONERROR);
        return false;
    }
    if (d.size() > (32u << 20)) {
        MessageBoxW(g_hwnd, T(L"Dosya çok büyük (en fazla 32 MB)."), APP_NAME, MB_ICONWARNING);
        return false;
    }
    std::wstring body = NormalizeNewlines(DecodeText(d));
    std::wstring title; bool has = false; uint64_t due = 0;
    int kind = NK_MD;
    std::wstring ext;
    {
        std::wstring fn = path.substr(path.find_last_of(L"\\/") == std::wstring::npos ? 0 : path.find_last_of(L"\\/") + 1);
        size_t dot = fn.find_last_of(L'.');
        if (dot != std::wstring::npos) ext = ToLowerTR(fn.substr(dot));
    }
    if (ext == L".sql" || ext == L".json") {
        // Kod dosyası: önizlemede renkli görünmesi için kod bloğuna sar
        while (!body.empty() && (body.back() == L'\n' || body.back() == L'\r')) body.pop_back();
        std::wstring fence = body.find(L"```") != std::wstring::npos ? L"````" : L"```";
        body = fence + (ext == L".sql" ? L"sql" : L"json") + L"\r\n" + body + L"\r\n" + fence;
        title = FileStem(path) + ext;
    } else if (ext == L".txt") {
        title = FileStem(path);
        kind = NK_TXT;
    } else {
        ParseFrontMatter(body, title, has, due);
    }
    if (title.empty()) {
        size_t p = 0;
        while (p < body.size()) {
            size_t e = body.find(L"\r\n", p);
            std::wstring ln = Trim(body.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p));
            if (!ln.empty()) { if (StartsWith(ln, L"# ")) title = Trim(ln.substr(2)); break; }
            if (e == std::wstring::npos) break;
            p = e + 2;
        }
    }
    if (title.empty()) title = FileStem(path);
    // Aynı not zaten varsa yenisini ekleme, onu aç
    for (const Note& n : g_notes)
        if (n.title == title && n.body == body) { OpenNote(n.id); SetPreview(true); return true; }
    NewNote(title, body, has, due, kind);
    SetPreview(true);   // dosyadan açılan not önizlemede gösterilir
    return true;
}

static std::string NoteToMd(const Note& n) {
    std::wstring s;
    if (n.hasDue) {
        std::wstring t = n.title;
        std::wstring esc;
        for (wchar_t c : t) { if (c == L'"' || c == L'\\') esc += L'\\'; esc += c; }
        s += L"---\r\ntitle: \"" + esc + L"\"\r\ndue: " + FormatISO(n.due) + L"\r\n---\r\n\r\n";
    }
    if (n.kind == NK_SQL || n.kind == NK_JSON) {
        std::wstring b = n.body;
        while (!b.empty() && (b.back() == L'\n' || b.back() == L'\r')) b.pop_back();
        std::wstring fence = b.find(L"```") != std::wstring::npos ? L"````" : L"```";
        s += fence + KindCode(n.kind) + L"\r\n" + b + L"\r\n" + fence + L"\r\n";
    } else s += n.body;
    return ToUtf8(s);
}

static void ImportDialog() {
    wchar_t file[MAX_PATH * 4] = L"";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    std::wstring flt = std::wstring(T(L"Desteklenen dosyalar")) + L" (*.md;*.txt;*.sql;*.json)" + L'\0' +
                       L"*.md;*.markdown;*.mdown;*.mkd;*.txt;*.sql;*.json" + L'\0' +
                       T(L"Markdown dosyaları") + L" (*.md;*.markdown)" + L'\0' + L"*.md;*.markdown;*.mdown;*.mkd" + L'\0' +
                       T(L"Metin dosyaları") + L" (*.txt)" + L'\0' + L"*.txt" + L'\0' +
                       T(L"SQL dosyaları") + L" (*.sql)" + L'\0' + L"*.sql" + L'\0' +
                       T(L"JSON dosyaları") + L" (*.json)" + L'\0' + L"*.json" + L'\0' +
                       T(L"Tüm dosyalar") + L" (*.*)" + L'\0' + L"*.*" + L'\0' + L'\0';
    ofn.lpstrFilter = flt.c_str();
    ofn.lpstrFile = file; ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrTitle = T(L"Dosya içe aktar");
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return;
    std::wstring first = file;
    const wchar_t* p = file + first.size() + 1;
    if (*p == 0) { ImportFile(first); }
    else {
        while (*p) { std::wstring name = p; ImportFile(first + L"\\" + name); p += name.size() + 1; }
    }
    SaveData();
}

// Notun yalnızca SQL ya da JSON kod bloklarından oluşup oluşmadığına bakar.
// Öyleyse dışa aktarmada o biçim önerilir.
static std::wstring NoteCodeKind(const std::wstring& body) {
    std::vector<FenceBlock> fb = FindFences(body);
    if (fb.size() != 1) return L"";
    std::wstring lang = ToLowerTR(fb[0].lang);
    std::wstring kind = LangIsSql(lang) ? L"sql" : LangIsJson(lang) ? L"json" : L"";
    if (kind.empty()) return L"";
    // Blok dışında yazı varsa bu bir Markdown notudur
    std::wstring rest = body.substr(0, fb[0].start) + body.substr(fb[0].end);
    std::wstring t;
    for (wchar_t c : rest) if (c != L'`' && c != L'~' && !iswspace(c)) t += c;
    // Geriye yalnızca çit satırındaki dil adı kalmalı
    if (t != fb[0].lang) return L"";
    return kind;
}

// .sql / .json olarak dışa aktarırken yalnızca o dildeki kod bloklarının içeriği yazılır.
// Notta o dilde blok yoksa notun metni olduğu gibi yazılır.
static std::wstring CodeForExport(const std::wstring& body, bool sql) {
    std::wstring out;
    for (const FenceBlock& f : FindFences(body)) {
        std::wstring lang = ToLowerTR(f.lang);
        if (sql ? !LangIsSql(lang) : !LangIsJson(lang)) continue;
        std::wstring code = body.substr(f.start, f.end - f.start);
        while (!code.empty() && (code.back() == L'\n' || code.back() == L'\r')) code.pop_back();
        if (!out.empty()) out += sql ? L"\r\n\r\n" : L"\r\n";
        out += code;
        if (!sql) break;   // JSON dosyası tek bir belge olmalı
    }
    if (out.empty()) out = body;
    return out + L"\r\n";
}

static void StartHtmlExport(const Note& n, const std::wstring& path);
static bool HtmlExportAvailable();
static bool PdfExportAvailable();
static void StartPdfExport(const Note& n, const std::wstring& path);

static void ExportCurrent() {
    CommitCurrent();
    Note* n = FindNote(g_curId);
    if (!n) return;
    std::wstring kind = n->kind == NK_SQL ? L"sql" : n->kind == NK_JSON ? L"json" : n->kind == NK_TXT ? L"txt"
                      : n->kind == NK_MD ? NoteCodeKind(n->body) : L"";
    std::wstring base = SanitizeFileName(DisplayTitle(*n));
    // Başlık zaten uzantı taşıyorsa (ör. "rapor.sql") tekrar eklenmesin
    for (const wchar_t* e : { L".sql", L".json", L".md", L".txt", L".html" }) {
        size_t el = lstrlenW(e);
        if (base.size() > el && ToLowerTR(base.substr(base.size() - el)) == e) { base.resize(base.size() - el); break; }
    }
    std::wstring defExt = kind.empty() ? L"md" : kind;
    wchar_t file[MAX_PATH * 2];
    lstrcpynW(file, (base + L"." + defExt).c_str(), ARRAYSIZE(file));
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    std::wstring flt = std::wstring(T(L"Markdown dosyaları")) + L" (*.md)" + L'\0' + L"*.md" + L'\0' +
                       T(L"Metin dosyaları") + L" (*.txt)" + L'\0' + L"*.txt" + L'\0' +
                       T(L"SQL dosyaları") + L" (*.sql)" + L'\0' + L"*.sql" + L'\0' +
                       T(L"JSON dosyaları") + L" (*.json)" + L'\0' + L"*.json" + L'\0' + L'\0';
    ofn.lpstrFilter = flt.c_str();
    ofn.nFilterIndex = kind == L"sql" ? 3 : kind == L"json" ? 4 : kind == L"txt" ? 2 : 1;
    ofn.lpstrFile = file; ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrDefExt = defExt.c_str();
    ofn.lpstrTitle = T(L"Notu dışa aktar");
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) return;
    // Biçimi önce dosya uzantısından, yoksa seçilen filtreden belirle
    std::wstring path = file, ext;
    size_t dot = path.find_last_of(L'.'), sl = path.find_last_of(L"\\/");
    if (dot != std::wstring::npos && (sl == std::wstring::npos || dot > sl)) ext = ToLowerTR(path.substr(dot));
    if (ext != L".md" && ext != L".markdown" && ext != L".txt" && ext != L".sql" && ext != L".json" &&
        ext != L".html" && ext != L".htm") {
        static const wchar_t* byIdx[] = { L".md", L".md", L".txt", L".sql", L".json" };
        ext = byIdx[ofn.nFilterIndex <= 4 ? ofn.nFilterIndex : 1];
    }
    if (ext == L".html" || ext == L".htm") { StartHtmlExport(*n, file); return; }
    std::string data;
    if (ext == L".txt")       data = ToUtf8(n->body);
    else if (ext == L".sql")  data = ToUtf8(CodeForExport(n->body, true));
    else if (ext == L".json") data = ToUtf8(CodeForExport(n->body, false));
    else                      data = NoteToMd(*n);
    if (!WriteFileAll(file, data.data(), data.size()))
        MessageBoxW(g_hwnd, T(L"Dosya yazılamadı."), APP_NAME, MB_ICONERROR);
}

// Dosya > Notu HTML olarak dışa aktar
static void ExportHtml() {
    CommitCurrent();
    Note* n = FindNote(g_curId);
    if (!n) return;
    if (!HtmlExportAvailable()) {
        MessageBoxW(g_hwnd, T(L"HTML olarak dışa aktarmak için WebView2 önizlemesi gerekir."), APP_NAME, MB_ICONINFORMATION);
        return;
    }
    std::wstring base = SanitizeFileName(DisplayTitle(*n));
    for (const wchar_t* e : { L".sql", L".json", L".md", L".txt", L".html" }) {
        size_t el = lstrlenW(e);
        if (base.size() > el && ToLowerTR(base.substr(base.size() - el)) == e) { base.resize(base.size() - el); break; }
    }
    wchar_t file[MAX_PATH * 2];
    lstrcpynW(file, (base + L".html").c_str(), ARRAYSIZE(file));
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    std::wstring flt = std::wstring(T(L"HTML sayfası")) + L" (*.html)" + L'\0' + L"*.html;*.htm" + L'\0' + L'\0';
    ofn.lpstrFilter = flt.c_str();
    ofn.lpstrFile = file; ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrDefExt = L"html";
    ofn.lpstrTitle = T(L"Notu HTML olarak dışa aktar");
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) return;
    StartHtmlExport(*n, file);
}

// Dosya > Notu PDF olarak dışa aktar
static void ExportPdf() {
    CommitCurrent();
    Note* n = FindNote(g_curId);
    if (!n) return;
    if (!HtmlExportAvailable()) {
        MessageBoxW(g_hwnd, T(L"PDF olarak dışa aktarmak için WebView2 önizlemesi gerekir."), APP_NAME, MB_ICONINFORMATION);
        return;
    }
    if (!PdfExportAvailable()) {
        MessageBoxW(g_hwnd, T(L"Bu bilgisayardaki WebView2 sürümü PDF oluşturmayı desteklemiyor. Microsoft Edge WebView2'yi güncelleyin."), APP_NAME, MB_ICONINFORMATION);
        return;
    }
    std::wstring base = SanitizeFileName(DisplayTitle(*n));
    for (const wchar_t* e : { L".sql", L".json", L".md", L".txt", L".html", L".pdf" }) {
        size_t el = lstrlenW(e);
        if (base.size() > el && ToLowerTR(base.substr(base.size() - el)) == e) { base.resize(base.size() - el); break; }
    }
    wchar_t file[MAX_PATH * 2];
    lstrcpynW(file, (base + L".pdf").c_str(), ARRAYSIZE(file));
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    std::wstring flt = std::wstring(T(L"PDF belgesi")) + L" (*.pdf)" + L'\0' + L"*.pdf" + L'\0' + L'\0';
    ofn.lpstrFilter = flt.c_str();
    ofn.lpstrFile = file; ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrDefExt = L"pdf";
    ofn.lpstrTitle = T(L"Notu PDF olarak dışa aktar");
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) return;
    StartPdfExport(*n, file);
}

static void ExportAll() {
    CommitCurrent();
    if (g_notes.empty()) { MessageBoxW(g_hwnd, T(L"Dışa aktarılacak not yok."), APP_NAME, MB_ICONINFORMATION); return; }
    if (MessageBoxW(g_hwnd, T(L"Tüm notlar seçeceğiniz klasöre ŞİFRESİZ .md dosyaları olarak yazılacak.\n\nDevam edilsin mi?"),
                    APP_NAME, MB_YESNO | MB_ICONWARNING) != IDYES) return;
    BROWSEINFOW bi = {};
    bi.hwndOwner = g_hwnd;
    bi.lpszTitle = T(L"Notların kaydedileceği klasörü seçin");
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t dir[MAX_PATH];
    BOOL ok = SHGetPathFromIDListW(pidl, dir);
    CoTaskMemFree(pidl);
    if (!ok) return;
    int count = 0, fail = 0;
    for (const Note& n : g_notes) {
        std::wstring base = std::wstring(dir) + L"\\" + SanitizeFileName(DisplayTitle(n));
        std::wstring path = base + L".md";
        for (int k = 2; FileExists(path) && k < 1000; k++) path = base + L" (" + std::to_wstring(k) + L").md";
        std::string data = NoteToMd(n);
        if (WriteFileAll(path, data.data(), data.size())) count++; else fail++;
    }
    std::wstring m = Fmt(T(L"%1 not dışa aktarıldı."), std::to_wstring(count));
    if (fail) m += L"\n" + Fmt(T(L"%1 not yazılamadı."), std::to_wstring(fail));
    MessageBoxW(g_hwnd, m.c_str(), APP_NAME, MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------
//  Markdown önizleme (RichEdit)
// ---------------------------------------------------------------------
struct Seg { std::wstring t; bool b = false, i = false, s = false, code = false; std::wstring url; };
struct CStyle {
    int pt = 11; bool b = false, i = false, s = false, u = false, mono = false, link = false;
    COLORREF fg = CLR_INVALID, bg = CLR_INVALID; const wchar_t* face = nullptr;
};

static bool IsUrlStart(const std::wstring& s, size_t i) {
    if (i > 0 && (iswalnum(s[i - 1]) || s[i - 1] == L'/')) return false;
    return s.compare(i, 7, L"http://") == 0 || s.compare(i, 8, L"https://") == 0 || s.compare(i, 4, L"www.") == 0;
}

static std::vector<Seg> ParseInline(const std::wstring& s) {
    std::vector<Seg> out;
    Seg cur;
    bool b = false, it = false, st = false;
    wchar_t itCh = 0;
    auto flush = [&]() {
        if (!cur.t.empty()) { cur.b = b; cur.i = it; cur.s = st; out.push_back(cur); }
        cur = Seg();
    };
    auto push = [&](Seg sg) { sg.b = sg.b || b; sg.i = sg.i || it; sg.s = sg.s || st; out.push_back(sg); };
    size_t i = 0, n = s.size();
    while (i < n) {
        wchar_t c = s[i];
        if (c == L'\\' && i + 1 < n && wcschr(L"\\`*_{}[]()#+-.!~>|", s[i + 1])) { cur.t += s[i + 1]; i += 2; continue; }
        if (c == L'`') {
            size_t j = s.find(L'`', i + 1);
            if (j != std::wstring::npos) { flush(); Seg cs; cs.t = s.substr(i + 1, j - i - 1); cs.code = true; push(cs); i = j + 1; continue; }
        }
        if (c == L'[' || (c == L'!' && i + 1 < n && s[i + 1] == L'[')) {
            bool img = c == L'!';
            size_t lb = img ? i + 1 : i;
            size_t close = s.find(L"](", lb + 1);
            size_t end = close == std::wstring::npos ? std::wstring::npos : s.find(L')', close + 2);
            if (end != std::wstring::npos) {
                std::wstring text = s.substr(lb + 1, close - lb - 1);
                std::wstring url = Trim(s.substr(close + 2, end - close - 2));
                size_t sp = url.find(L' ');
                if (sp != std::wstring::npos) url = url.substr(0, sp);
                if (url.size() >= 2 && url[0] == L'<' && url.back() == L'>') url = url.substr(1, url.size() - 2);
                flush();
                Seg ls;
                if (img) ls.t = T(L"[görsel: ") + (text.empty() ? url : text) + L"]";
                else ls.t = text.empty() ? url : text;
                ls.url = url;
                push(ls);
                i = end + 1;
                continue;
            }
        }
        if (c == L'<') {
            size_t j = s.find(L'>', i + 1);
            if (j != std::wstring::npos) {
                std::wstring u = s.substr(i + 1, j - i - 1);
                if (StartsWith(u, L"http://") || StartsWith(u, L"https://") || StartsWith(u, L"mailto:")) {
                    flush(); Seg ls; ls.t = u; ls.url = u; push(ls); i = j + 1; continue;
                }
            }
        }
        if (IsUrlStart(s, i)) {
            size_t j = i;
            while (j < n && !iswspace(s[j]) && s[j] != L'<' && s[j] != L'>' && s[j] != L'"') j++;
            while (j > i && wcschr(L".,;:!?)'*_", s[j - 1])) j--;
            flush(); Seg ls; ls.t = s.substr(i, j - i); ls.url = ls.t; push(ls); i = j; continue;
        }
        if ((c == L'*' || c == L'_') && i + 1 < n && s[i + 1] == c) {
            std::wstring mk(2, c);
            if (b) { flush(); b = false; i += 2; continue; }
            if (i + 2 < n && s[i + 2] != L' ' && s.find(mk, i + 2) != std::wstring::npos) { flush(); b = true; i += 2; continue; }
        }
        if (c == L'~' && i + 1 < n && s[i + 1] == L'~') {
            if (st) { flush(); st = false; i += 2; continue; }
            if (s.find(L"~~", i + 2) != std::wstring::npos) { flush(); st = true; i += 2; continue; }
        }
        if (c == L'*' || c == L'_') {
            if (it && c == itCh) { flush(); it = false; i++; continue; }
            if (!it && (c == L'*' || i == 0 || !iswalnum(s[i - 1])) && i + 1 < n && s[i + 1] != L' ' &&
                s.find(c, i + 1) != std::wstring::npos) {
                flush(); it = true; itCh = c; i++; continue;
            }
        }
        cur.t += c;
        i++;
    }
    flush();
    return out;
}

static void PvInsert(const std::wstring& txt, const CStyle& cs, const std::wstring& url = L"") {
    if (txt.empty()) return;
    CHARRANGE cr = { g_pvPos, g_pvPos };
    SendMessageW(g_hPrev, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(g_hPrev, EM_REPLACESEL, FALSE, (LPARAM)txt.c_str());
    CHARRANGE after = {};
    SendMessageW(g_hPrev, EM_EXGETSEL, 0, (LPARAM)&after);
    LONG start = g_pvPos, end = after.cpMax;
    CHARRANGE sel = { start, end };
    SendMessageW(g_hPrev, EM_EXSETSEL, 0, (LPARAM)&sel);
    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_BOLD | CFM_ITALIC | CFM_STRIKEOUT | CFM_UNDERLINE | CFM_LINK | CFM_COLOR |
                CFM_BACKCOLOR | CFM_FACE | CFM_SIZE;
    if (cs.b) cf.dwEffects |= CFE_BOLD;
    if (cs.i) cf.dwEffects |= CFE_ITALIC;
    if (cs.s) cf.dwEffects |= CFE_STRIKEOUT;
    if (cs.u) cf.dwEffects |= CFE_UNDERLINE;
    if (cs.link) cf.dwEffects |= CFE_LINK;
    if (cs.fg == CLR_INVALID) cf.dwEffects |= CFE_AUTOCOLOR; else cf.crTextColor = cs.fg;
    if (cs.bg == CLR_INVALID) cf.dwEffects |= CFE_AUTOBACKCOLOR; else cf.crBackColor = cs.bg;
    cf.yHeight = cs.pt * 20;
    lstrcpynW(cf.szFaceName, cs.face ? cs.face : (cs.mono ? L"Consolas" : L"Segoe UI"), LF_FACESIZE);
    SendMessageW(g_hPrev, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    if (cs.link) g_links.push_back(LinkRange{ start, end, url });
    g_pvPos = end;
}
static void PvEndPara(LONG ps, LONG indent, LONG offset, LONG before, LONG after) {
    CStyle cs;
    PvInsert(L"\r", cs);
    CHARRANGE cr = { ps, g_pvPos };
    SendMessageW(g_hPrev, EM_EXSETSEL, 0, (LPARAM)&cr);
    PARAFORMAT2 pf;
    ZeroMemory(&pf, sizeof(pf));
    pf.cbSize = sizeof(pf);
    pf.dwMask = PFM_STARTINDENT | PFM_OFFSET | PFM_SPACEBEFORE | PFM_SPACEAFTER;
    pf.dxStartIndent = indent; pf.dxOffset = offset;
    pf.dySpaceBefore = before; pf.dySpaceAfter = after;
    SendMessageW(g_hPrev, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
}
static void PvInline(const std::wstring& text, const CStyle& base) {
    for (const Seg& sg : ParseInline(text)) {
        CStyle cs = base;
        cs.b = cs.b || sg.b; cs.i = cs.i || sg.i; cs.s = cs.s || sg.s;
        if (sg.code) { cs.mono = true; cs.bg = RGB(240, 241, 244); cs.fg = RGB(190, 40, 80); cs.pt = std::max(base.pt - 1, 9); }
        if (!sg.url.empty()) { cs.link = true; cs.u = true; cs.fg = RGB(0, 102, 204); }
        PvInsert(sg.t, cs, sg.url);
    }
}
static bool IsHr(const std::wstring& t) {
    wchar_t ch = 0; int cnt = 0;
    for (wchar_t c : t) {
        if (c == L' ') continue;
        if (c != L'-' && c != L'*' && c != L'_') return false;
        if (ch && c != ch) return false;
        ch = c; cnt++;
    }
    return cnt >= 3;
}
static bool IsTableSep(const std::wstring& t) {
    bool dash = false;
    for (wchar_t c : t) { if (c == L'-') dash = true; else if (!wcschr(L"|: \t", c)) return false; }
    return dash;
}

static void RenderPreview() {
    std::wstring text = GetText(g_hBody);
    if (const Note* cn = FindNote(g_curId))
        if (cn->kind != NK_MD && cn->kind != NK_HTML) text = L"```\n" + text + L"\n```";   // olduğu gibi göster
    SendMessageW(g_hPrev, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_hPrev, EM_SETREADONLY, FALSE, 0);
    SetWindowTextW(g_hPrev, L"");
    g_links.clear();
    g_pvPos = 0;

    std::vector<std::wstring> lines;
    size_t p = 0;
    for (;;) {
        size_t e = text.find(L'\n', p);
        std::wstring ln = text.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p);
        if (!ln.empty() && ln.back() == L'\r') ln.pop_back();
        lines.push_back(ln);
        if (e == std::wstring::npos) break;
        p = e + 1;
    }
    while (!lines.empty() && Trim(lines.back()).empty()) lines.pop_back();

    if (lines.empty()) {
        CStyle cs; cs.i = true; cs.fg = RGB(140, 140, 140);
        PvInsert(T(L"Bu not henüz boş."), cs);
    }

    bool inCode = false, prevTable = false;
    for (const std::wstring& raw : lines) {
        size_t lead = 0; int col = 0;
        while (lead < raw.size() && (raw[lead] == L' ' || raw[lead] == L'\t')) { col += raw[lead] == L'\t' ? 4 : 1; lead++; }
        std::wstring t = raw.substr(lead);
        LONG ps = g_pvPos;

        if (StartsWith(t, L"```") || StartsWith(t, L"~~~")) { inCode = !inCode; prevTable = false; continue; }
        if (inCode) {
            CStyle cs; cs.mono = true; cs.pt = 10; cs.bg = RGB(243, 244, 246); cs.fg = RGB(36, 41, 47);
            PvInsert(raw.empty() ? std::wstring(L" ") : ExpandTabs(raw) + L" ", cs);
            PvEndPara(ps, 300, 0, 0, 0);
            continue;
        }
        if (t.empty()) { PvEndPara(ps, 0, 0, 0, 0); prevTable = false; continue; }

        // Başlık
        int h = 0;
        while (h < (int)t.size() && h < 7 && t[h] == L'#') h++;
        if (h >= 1 && h <= 6 && ((int)t.size() == h || t[h] == L' ')) {
            std::wstring c = Trim(t.substr(h));
            while (!c.empty() && c.back() == L'#') c.pop_back();
            static const int sz[] = { 22, 18, 15, 13, 12, 11 };
            CStyle base; base.pt = sz[h - 1]; base.b = true;
            if (h <= 2) base.fg = RGB(25, 45, 90);
            PvInline(Trim(c), base);
            PvEndPara(ps, 0, 0, h <= 2 ? 240 : 160, 80);
            prevTable = false;
            continue;
        }
        // Yatay çizgi
        if (IsHr(t)) {
            CStyle cs; cs.fg = RGB(190, 190, 190);
            PvInsert(std::wstring(48, L'\x2500'), cs);
            PvEndPara(ps, 0, 0, 60, 60);
            prevTable = false;
            continue;
        }
        // Alıntı
        if (t[0] == L'>') {
            size_t q = 0; int depth = 0;
            while (q < t.size() && (t[q] == L'>' || t[q] == L' ')) { if (t[q] == L'>') depth++; q++; }
            CStyle bar; bar.fg = RGB(150, 165, 195); bar.b = true;
            PvInsert(L"\x258E ", bar);
            CStyle base; base.fg = RGB(90, 98, 110); base.i = true;
            PvInline(t.substr(q), base);
            PvEndPara(ps, 240 * depth, 0, 40, 40);
            prevTable = false;
            continue;
        }
        // Tablo
        if (t[0] == L'|') {
            if (IsTableSep(t)) continue;
            std::wstring row = t;
            if (!row.empty() && row[0] == L'|') row.erase(0, 1);
            if (!row.empty() && row.back() == L'|') row.pop_back();
            std::vector<std::wstring> cells;
            size_t a = 0;
            for (;;) {
                size_t bpos = row.find(L'|', a);
                cells.push_back(Trim(row.substr(a, bpos == std::wstring::npos ? std::wstring::npos : bpos - a)));
                if (bpos == std::wstring::npos) break;
                a = bpos + 1;
            }
            CStyle base; base.b = !prevTable;
            CStyle sep; sep.fg = RGB(170, 170, 170);
            for (size_t k = 0; k < cells.size(); k++) {
                if (k) PvInsert(L"   \x2502   ", sep);
                PvInline(cells[k], base);
            }
            PvEndPara(ps, 120, 0, 20, 20);
            prevTable = true;
            continue;
        }
        prevTable = false;

        LONG ind = 360 * (col / 2);
        bool bulletCh = t.size() >= 2 && (t[0] == L'-' || t[0] == L'*' || t[0] == L'+') && t[1] == L' ';
        // Yapılacak listesi
        if (bulletCh && t.size() >= 5 && t[2] == L'[' && (t[3] == L' ' || t[3] == L'x' || t[3] == L'X') && t[4] == L']') {
            bool done = t[3] != L' ';
            CStyle box; box.face = L"Segoe UI Symbol"; box.fg = done ? RGB(40, 140, 60) : RGB(110, 110, 110);
            PvInsert(done ? L"\x2611  " : L"\x2610  ", box);
            CStyle base;
            if (done) { base.s = true; base.fg = RGB(130, 130, 130); }
            PvInline(Trim(t.substr(5)), base);
            PvEndPara(ps, ind + 200, 360, 20, 20);
            continue;
        }
        // Madde işareti
        if (bulletCh) {
            static const wchar_t* bl[] = { L"\x2022", L"\x25E6", L"\x25AA" };
            CStyle bs; bs.fg = RGB(70, 70, 70);
            PvInsert(std::wstring(bl[(col / 2) % 3]) + L"  ", bs);
            PvInline(t.substr(2), CStyle());
            PvEndPara(ps, ind + 200, 260, 20, 20);
            continue;
        }
        // Numaralı liste
        size_t d = 0;
        while (d < t.size() && iswdigit(t[d])) d++;
        if (d > 0 && d < 10 && d + 1 < t.size() && (t[d] == L'.' || t[d] == L')') && t[d + 1] == L' ') {
            CStyle ns; ns.fg = RGB(70, 70, 70);
            PvInsert(t.substr(0, d + 1) + L"  ", ns);
            PvInline(t.substr(d + 2), CStyle());
            PvEndPara(ps, ind + 200, 360, 20, 20);
            continue;
        }
        // Normal paragraf
        PvInline(t, CStyle());
        PvEndPara(ps, ind, 0, 0, 60);
    }

    CHARRANGE top = { 0, 0 };
    SendMessageW(g_hPrev, EM_EXSETSEL, 0, (LPARAM)&top);
    SendMessageW(g_hPrev, EM_SETREADONLY, TRUE, 0);
    SendMessageW(g_hPrev, WM_VSCROLL, SB_TOP, 0);
    SendMessageW(g_hPrev, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_hPrev, NULL, TRUE);
}

static void OpenUrl(std::wstring url) {
    url = Trim(url);
    if (StartsWith(url, L"www.")) url = L"https://" + url;
    std::wstring low = ToLowerTR(url);
    if (!(StartsWith(low, L"http://") || StartsWith(low, L"https://") || StartsWith(low, L"mailto:"))) {
        MessageBoxW(g_hwnd, T(L"Güvenlik nedeniyle yalnızca web (http/https) ve e-posta bağlantıları açılabilir."),
                    APP_NAME, MB_ICONINFORMATION);
        return;
    }
    ShellExecuteW(g_hwnd, L"open", url.c_str(), NULL, NULL, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------------
//  WebView2 önizleme (Edge/Chromium). Yoksa RichEdit önizlemeye düşülür.
//  Arayüz tanımları WebView2 SDK'daki vtable sırasına göre (yalnız gerekenler).
// ---------------------------------------------------------------------
struct KEvToken { __int64 value; };
struct WvColor { BYTE A, R, G, B; };
struct ICoreWebView2;
struct ICoreWebView2Controller;
struct ICoreWebView2Environment;
struct ICoreWebView2Settings;
struct ICoreWebView2PrintSettings;
struct IWvPrintToPdf;
struct ICoreWebView2NavigationStartingEventArgs;
struct ICoreWebView2NewWindowRequestedEventArgs;
struct ICoreWebView2WebMessageReceivedEventArgs;
struct ICoreWebView2AcceleratorKeyPressedEventArgs;

#define WV_SLOT(n) virtual HRESULT STDMETHODCALLTYPE slot_##n() = 0;

struct IWvEnvCompleted : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT, ICoreWebView2Environment*) = 0; };
struct IWvCtlCompleted : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT, ICoreWebView2Controller*) = 0; };
struct IWvNavStarting  : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs*) = 0; };
struct IWvNewWindow    : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs*) = 0; };
struct IWvWebMessage   : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*) = 0; };
struct IWvAccelKey     : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs*) = 0; };

struct ICoreWebView2Environment : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateCoreWebView2Controller(HWND parent, IWvCtlCompleted* handler) = 0;
};
struct ICoreWebView2Controller : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_IsVisible(BOOL*) = 0;                 // 1
    virtual HRESULT STDMETHODCALLTYPE put_IsVisible(BOOL) = 0;                  // 2
    virtual HRESULT STDMETHODCALLTYPE get_Bounds(RECT*) = 0;                    // 3
    virtual HRESULT STDMETHODCALLTYPE put_Bounds(RECT) = 0;                     // 4
    WV_SLOT(5) WV_SLOT(6) WV_SLOT(7) WV_SLOT(8) WV_SLOT(9)
    virtual HRESULT STDMETHODCALLTYPE MoveFocus(int reason) = 0;                // 10
    WV_SLOT(11) WV_SLOT(12) WV_SLOT(13) WV_SLOT(14) WV_SLOT(15) WV_SLOT(16)
    virtual HRESULT STDMETHODCALLTYPE add_AcceleratorKeyPressed(IWvAccelKey*, KEvToken*) = 0; // 17
    WV_SLOT(18) WV_SLOT(19) WV_SLOT(20)
    virtual HRESULT STDMETHODCALLTYPE NotifyParentWindowPositionChanged() = 0;  // 21
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;                              // 22
    virtual HRESULT STDMETHODCALLTYPE get_CoreWebView2(ICoreWebView2**) = 0;    // 23
};
struct ICoreWebView2Controller2 : ICoreWebView2Controller {
    virtual HRESULT STDMETHODCALLTYPE get_DefaultBackgroundColor(WvColor*) = 0; // 24
    virtual HRESULT STDMETHODCALLTYPE put_DefaultBackgroundColor(WvColor) = 0;  // 25
};
struct ICoreWebView2 : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_Settings(ICoreWebView2Settings**) = 0;          // 1
    WV_SLOT(2) WV_SLOT(3)
    virtual HRESULT STDMETHODCALLTYPE NavigateToString(LPCWSTR) = 0;                      // 4
    virtual HRESULT STDMETHODCALLTYPE add_NavigationStarting(IWvNavStarting*, KEvToken*) = 0; // 5
    WV_SLOT(6) WV_SLOT(7) WV_SLOT(8) WV_SLOT(9) WV_SLOT(10) WV_SLOT(11) WV_SLOT(12) WV_SLOT(13)
    WV_SLOT(14) WV_SLOT(15) WV_SLOT(16) WV_SLOT(17) WV_SLOT(18) WV_SLOT(19) WV_SLOT(20) WV_SLOT(21)
    WV_SLOT(22) WV_SLOT(23) WV_SLOT(24) WV_SLOT(25) WV_SLOT(26) WV_SLOT(27) WV_SLOT(28) WV_SLOT(29)
    virtual HRESULT STDMETHODCALLTYPE PostWebMessageAsJson(LPCWSTR) = 0;                  // 30
    WV_SLOT(31)
    virtual HRESULT STDMETHODCALLTYPE add_WebMessageReceived(IWvWebMessage*, KEvToken*) = 0; // 32
    WV_SLOT(33) WV_SLOT(34) WV_SLOT(35) WV_SLOT(36) WV_SLOT(37) WV_SLOT(38) WV_SLOT(39) WV_SLOT(40) WV_SLOT(41)
    virtual HRESULT STDMETHODCALLTYPE add_NewWindowRequested(IWvNewWindow*, KEvToken*) = 0; // 42
};
struct ICoreWebView2_7 : ICoreWebView2 {
    WV_SLOT(43) WV_SLOT(44) WV_SLOT(45) WV_SLOT(46) WV_SLOT(47) WV_SLOT(48) WV_SLOT(49) WV_SLOT(50)
    WV_SLOT(51) WV_SLOT(52) WV_SLOT(53) WV_SLOT(54) WV_SLOT(55) WV_SLOT(56) WV_SLOT(57) WV_SLOT(58)
    WV_SLOT(59) WV_SLOT(60) WV_SLOT(61) WV_SLOT(62) WV_SLOT(63) WV_SLOT(64) WV_SLOT(65) WV_SLOT(66)
    WV_SLOT(67) WV_SLOT(68) WV_SLOT(69) WV_SLOT(70) WV_SLOT(71) WV_SLOT(72) WV_SLOT(73) WV_SLOT(74)
    WV_SLOT(75) WV_SLOT(76) WV_SLOT(77)
    virtual HRESULT STDMETHODCALLTYPE PrintToPdf(LPCWSTR, ICoreWebView2PrintSettings*, IWvPrintToPdf*) = 0; // 78
};
// PDF: ICoreWebView2_7::PrintToPdf (78), ICoreWebView2Environment6::CreatePrintSettings (12)
struct ICoreWebView2PrintSettings : IUnknown {
    WV_SLOT(1)
    virtual HRESULT STDMETHODCALLTYPE put_Orientation(int) = 0;                   // 2
    WV_SLOT(3)
    virtual HRESULT STDMETHODCALLTYPE put_ScaleFactor(double) = 0;                // 4
    WV_SLOT(5)
    virtual HRESULT STDMETHODCALLTYPE put_PageWidth(double) = 0;                  // 6
    WV_SLOT(7)
    virtual HRESULT STDMETHODCALLTYPE put_PageHeight(double) = 0;                 // 8
    WV_SLOT(9)
    virtual HRESULT STDMETHODCALLTYPE put_MarginTop(double) = 0;                  // 10
    WV_SLOT(11)
    virtual HRESULT STDMETHODCALLTYPE put_MarginBottom(double) = 0;               // 12
    WV_SLOT(13)
    virtual HRESULT STDMETHODCALLTYPE put_MarginLeft(double) = 0;                 // 14
    WV_SLOT(15)
    virtual HRESULT STDMETHODCALLTYPE put_MarginRight(double) = 0;                // 16
    WV_SLOT(17)
    virtual HRESULT STDMETHODCALLTYPE put_ShouldPrintBackgrounds(BOOL) = 0;       // 18
    WV_SLOT(19)
    virtual HRESULT STDMETHODCALLTYPE put_ShouldPrintSelectionOnly(BOOL) = 0;     // 20
    WV_SLOT(21)
    virtual HRESULT STDMETHODCALLTYPE put_ShouldPrintHeaderAndFooter(BOOL) = 0;   // 22
    WV_SLOT(23)
    virtual HRESULT STDMETHODCALLTYPE put_HeaderTitle(LPCWSTR) = 0;               // 24
    WV_SLOT(25)
    virtual HRESULT STDMETHODCALLTYPE put_FooterUri(LPCWSTR) = 0;                 // 26
};
struct IWvPrintToPdf : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT, BOOL) = 0; };
struct ICoreWebView2Environment6 : ICoreWebView2Environment {
    WV_SLOT(2) WV_SLOT(3) WV_SLOT(4) WV_SLOT(5)        // Environment
    WV_SLOT(6)                                          // Environment2
    WV_SLOT(7) WV_SLOT(8)                               // Environment3
    WV_SLOT(9)                                          // Environment4
    WV_SLOT(10) WV_SLOT(11)                             // Environment5
    virtual HRESULT STDMETHODCALLTYPE CreatePrintSettings(ICoreWebView2PrintSettings**) = 0; // 12
};
struct ICoreWebView2Settings : IUnknown {
    WV_SLOT(1)
    virtual HRESULT STDMETHODCALLTYPE put_IsScriptEnabled(BOOL) = 0;              // 2
    WV_SLOT(3)
    virtual HRESULT STDMETHODCALLTYPE put_IsWebMessageEnabled(BOOL) = 0;          // 4
    WV_SLOT(5)
    virtual HRESULT STDMETHODCALLTYPE put_AreDefaultScriptDialogsEnabled(BOOL) = 0; // 6
    WV_SLOT(7)
    virtual HRESULT STDMETHODCALLTYPE put_IsStatusBarEnabled(BOOL) = 0;           // 8
    WV_SLOT(9)
    virtual HRESULT STDMETHODCALLTYPE put_AreDevToolsEnabled(BOOL) = 0;           // 10
    WV_SLOT(11)
    virtual HRESULT STDMETHODCALLTYPE put_AreDefaultContextMenusEnabled(BOOL) = 0; // 12
    WV_SLOT(13)
    virtual HRESULT STDMETHODCALLTYPE put_AreHostObjectsAllowed(BOOL) = 0;        // 14
    WV_SLOT(15)
    virtual HRESULT STDMETHODCALLTYPE put_IsZoomControlEnabled(BOOL) = 0;         // 16
    WV_SLOT(17)
    virtual HRESULT STDMETHODCALLTYPE put_IsBuiltInErrorPageEnabled(BOOL) = 0;    // 18
};
struct ICoreWebView2NavigationStartingEventArgs : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_Uri(LPWSTR*) = 0;     // 1
    WV_SLOT(2) WV_SLOT(3) WV_SLOT(4) WV_SLOT(5)
    virtual HRESULT STDMETHODCALLTYPE put_Cancel(BOOL) = 0;     // 6
};
struct ICoreWebView2NewWindowRequestedEventArgs : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_Uri(LPWSTR*) = 0;     // 1
    WV_SLOT(2) WV_SLOT(3)
    virtual HRESULT STDMETHODCALLTYPE put_Handled(BOOL) = 0;    // 4
};
struct ICoreWebView2WebMessageReceivedEventArgs : IUnknown {
    WV_SLOT(1) WV_SLOT(2)
    virtual HRESULT STDMETHODCALLTYPE TryGetWebMessageAsString(LPWSTR*) = 0; // 3
};
struct ICoreWebView2AcceleratorKeyPressedEventArgs : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_KeyEventKind(int*) = 0;  // 1
    virtual HRESULT STDMETHODCALLTYPE get_VirtualKey(UINT*) = 0;   // 2
    WV_SLOT(3) WV_SLOT(4) WV_SLOT(5)
    virtual HRESULT STDMETHODCALLTYPE put_Handled(BOOL) = 0;       // 6
};

static const GUID IID_WvEnvCompleted = { 0x4e8a3389, 0xc9d8, 0x4bd2, { 0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d } };
static const GUID IID_WvCtlCompleted = { 0x6c4819f3, 0xc9b7, 0x4260, { 0x81, 0x27, 0xc9, 0xf5, 0xbd, 0xe7, 0xf6, 0x8c } };
static const GUID IID_WvNavStarting  = { 0x9adbe429, 0xf36d, 0x432b, { 0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3 } };
static const GUID IID_WvNewWindow    = { 0xd4c185fe, 0xc81c, 0x4989, { 0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56, 0x51 } };
static const GUID IID_WvWebMessage   = { 0x57213f19, 0x00e6, 0x49fa, { 0x8e, 0x07, 0x89, 0x8e, 0xa0, 0x1e, 0xcb, 0xd2 } };
static const GUID IID_WvAccelKey     = { 0xb29c7e28, 0xfa79, 0x41a8, { 0x8e, 0x44, 0x65, 0x81, 0x1c, 0x76, 0xdc, 0xb2 } };
static const GUID IID_WvPrintToPdf   = { 0xccf1ef04, 0xfd8e, 0x4d5f, { 0xb2, 0xde, 0x09, 0x83, 0xe4, 0x1b, 0x8c, 0x36 } };
static const GUID IID_WvWebView7     = { 0x79c24d83, 0x09a3, 0x45ae, { 0x94, 0x18, 0x48, 0x7f, 0x32, 0xa5, 0x87, 0x40 } };
static const GUID IID_WvEnv6         = { 0xe59ee362, 0xacbd, 0x4857, { 0x9a, 0x8e, 0xd3, 0x64, 0x4d, 0x94, 0x59, 0xa9 } };
static const GUID IID_WvController2  = { 0xc979903e, 0xd4ca, 0x4228, { 0x92, 0xeb, 0x47, 0xee, 0x3f, 0xa9, 0x6e, 0xab } };

template <class I, const GUID* PIID, class... A>
class WvHandler : public I {
    LONG m_ref = 1;
    std::function<HRESULT(A...)> m_fn;
public:
    explicit WvHandler(std::function<HRESULT(A...)> f) : m_fn(std::move(f)) {}
    virtual ~WvHandler() {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID r, void** p) override {
        if (IsEqualIID(r, IID_IUnknown) || IsEqualIID(r, *PIID)) { *p = static_cast<I*>(this); AddRef(); return S_OK; }
        *p = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&m_ref); }
    ULONG STDMETHODCALLTYPE Release() override { LONG r = InterlockedDecrement(&m_ref); if (!r) delete this; return (ULONG)r; }
    HRESULT STDMETHODCALLTYPE Invoke(A... a) override { return m_fn ? m_fn(a...) : S_OK; }
};
typedef WvHandler<IWvEnvCompleted, &IID_WvEnvCompleted, HRESULT, ICoreWebView2Environment*> EnvCompletedH;
typedef WvHandler<IWvCtlCompleted, &IID_WvCtlCompleted, HRESULT, ICoreWebView2Controller*> CtlCompletedH;
typedef WvHandler<IWvNavStarting, &IID_WvNavStarting, ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs*> NavStartingH;
typedef WvHandler<IWvNewWindow, &IID_WvNewWindow, ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs*> NewWindowH;
typedef WvHandler<IWvWebMessage, &IID_WvWebMessage, ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*> WebMessageH;
typedef WvHandler<IWvPrintToPdf, &IID_WvPrintToPdf, HRESULT, BOOL> PrintToPdfH;
typedef WvHandler<IWvAccelKey, &IID_WvAccelKey, ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs*> AccelKeyH;

typedef HRESULT (STDAPICALLTYPE* PFN_CreateWvEnv)(PCWSTR, PCWSTR, IUnknown*, IWvEnvCompleted*);

enum { WV_NONE, WV_PENDING, WV_READY, WV_FAILED };
static int g_wvState = WV_NONE;
static bool g_wvPageReady = false;
static ICoreWebView2Controller* g_wvCtl = nullptr;
static ICoreWebView2* g_wv = nullptr;
static ICoreWebView2Environment6* g_wvEnv6 = nullptr;   // PDF için (eski WebView2 sürümlerinde yok)
static RECT g_wvRect = {};

static void RenderPreview();

static std::string LoadResText(int id) {
    HRSRC r = FindResourceW(g_hInst, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) return std::string();
    HGLOBAL g = LoadResource(g_hInst, r);
    const char* p = g ? (const char*)LockResource(g) : nullptr;
    return p ? std::string(p, SizeofResource(g_hInst, r)) : std::string();
}

static std::wstring JsonEsc(const std::wstring& s) {
    std::wstring o; o.reserve(s.size() + 16);
    for (wchar_t c : s) {
        switch (c) {
        case L'"': o += L"\\\""; break;
        case L'\\': o += L"\\\\"; break;
        case L'\n': o += L"\\n"; break;
        case L'\r': break;
        case L'\t': o += L"\\t"; break;
        default:
            if (c < 0x20 || c == 0x2028 || c == 0x2029) { wchar_t b[8]; swprintf(b, 8, L"\\u%04x", (unsigned)c); o += b; }
            else o += c;
        }
    }
    return o;
}

// ---------------------------------------------------------------------
//  Marginalia: kenar notları (çekirdek)
// ---------------------------------------------------------------------
static void Layout();

// Boşluk dizilerini tek boşluğa indirir; map[i] = sadeleştirilmiş i. karakterin kaynaktaki konumu
static std::wstring NormWs(const std::wstring& s, std::vector<size_t>* map = nullptr) {
    std::wstring o;
    bool sp = true;
    for (size_t i = 0; i < s.size(); i++) {
        wchar_t c = s[i];
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0xA0) {
            if (!sp) { o += L' '; if (map) map->push_back(i); }
            sp = true;
        } else {
            o += c; if (map) map->push_back(i);
            sp = false;
        }
    }
    return o;
}

// Sadeleştirilmiş metinde kenar notunun işaret ettiği yeri bulur (-1: bulunamadı)
static long FindAnchorNorm(const std::wstring& ns, const Margin& m) {
    const std::wstring& q = m.quote;
    if (q.empty()) return -1;
    long best = -1, bestScore = LONG_MIN;
    size_t p = 0;
    int guard = 0;
    while ((p = ns.find(q, p)) != std::wstring::npos && guard++ < 500) {
        long score = 0;
        size_t k = 0;
        while (k < m.prefix.size() && k < p && ns[p - 1 - k] == m.prefix[m.prefix.size() - 1 - k]) k++;
        score += (long)k * 2;
        size_t e = p + q.size();
        k = 0;
        while (k < m.suffix.size() && e + k < ns.size() && ns[e + k] == m.suffix[k]) k++;
        score += (long)k * 2;
        long dist = (long)p - (long)m.offset;
        if (dist < 0) dist = -dist;
        score -= std::min(dist / 50, 40L);
        if (score > bestScore) { bestScore = score; best = (long)p; }
        p++;
    }
    return best;
}

// Düzenleme kutusundaki karşılığı (ham konumlar); bulunamazsa false
static bool MarginSourceRange(const std::wstring& body, const Margin& m, size_t& a, size_t& b, long* normPos = nullptr) {
    std::vector<size_t> map;
    std::wstring ns = NormWs(body, &map);
    long i = FindAnchorNorm(ns, m);
    if (normPos) *normPos = i;
    if (i < 0) return false;
    a = map[(size_t)i];
    b = map[(size_t)i + m.quote.size() - 1] + 1;
    return true;
}

static bool SideVisible() {
    Note* n = FindNote(g_curId);
    return g_marginsOn && n && (!n->margins.empty() || g_marginsPinned) && (g_wvState == WV_PENDING || g_wvState == WV_READY);
}

static void SaveUiDword(const wchar_t* name, DWORD v) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\KisiselNotDefteri", 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&v, sizeof(v));
        RegCloseKey(k);
    }
}
static bool LoadUiDword(const wchar_t* name, DWORD& v) {
    HKEY k;
    bool ok = false;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\KisiselNotDefteri", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        DWORD sz = sizeof(v), type = 0;
        ok = RegQueryValueExW(k, name, NULL, &type, (BYTE*)&v, &sz) == ERROR_SUCCESS && type == REG_DWORD;
        RegCloseKey(k);
    }
    return ok;
}

// Kenar notu yazma penceresi
struct MarginDlgData { std::wstring quote, text; };
static INT_PTR CALLBACK MarginDlgProc(HWND d, UINT msg, WPARAM w, LPARAM l) {
    if (INT_PTR r = DlgColor(msg, w)) return r;
    switch (msg) {
    case WM_INITDIALOG: {
        MarginDlgData* p = (MarginDlgData*)l;
        SetWindowLongPtrW(d, DWLP_USER, l);
        std::wstring q = p->quote;
        if (q.size() > 160) q = q.substr(0, 160) + L"\x2026";
        q = L"\x201C" + q + L"\x201D";
        SetDlgItemTextW(d, IDC_MQUOTE, q.c_str());
        SetDlgItemTextW(d, IDC_MLABEL, T(L"Kenar notu:"));
        SetDlgItemTextW(d, IDC_MTEXT, NormalizeNewlines(p->text).c_str());
        SetDlgItemTextW(d, IDOK, T(L"Tamam"));
        SetDlgItemTextW(d, IDCANCEL, T(L"İptal"));
        SendMessageW(d, WM_SETICON, ICON_SMALL, (LPARAM)g_hIconSm);
        ThemeDialog(d);
        HWND e = GetDlgItem(d, IDC_MTEXT);
        SetFocus(e);
        SendMessageW(e, EM_SETSEL, (WPARAM)-1, -1);
        return FALSE;
    }
    case WM_COMMAND:
        if (LOWORD(w) == IDOK) {
            MarginDlgData* p = (MarginDlgData*)GetWindowLongPtrW(d, DWLP_USER);
            std::wstring t = GetText(GetDlgItem(d, IDC_MTEXT));
            if (Trim(t).empty()) { SetFocus(GetDlgItem(d, IDC_MTEXT)); return TRUE; }
            p->text = t;
            EndDialog(d, IDOK);
            return TRUE;
        }
        if (LOWORD(w) == IDCANCEL) { EndDialog(d, IDCANCEL); return TRUE; }
        break;
    }
    return FALSE;
}
static bool AskMarginText(const std::wstring& quote, std::wstring& text) {
    MarginDlgData dd{ quote, text };
    if (DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_MARGIN), g_hwnd, MarginDlgProc, (LPARAM)&dd) != IDOK) return false;
    text = Trim(dd.text);
    return true;
}

static Margin* FindMargin(Note* n, uint32_t id) {
    if (!n) return nullptr;
    for (Margin& m : n->margins) if (m.id == id) return &m;
    return nullptr;
}
static void UpdateMarginButton();
static void PreviewRefresh();

static void MarginsChanged(Note* n) {
    if (n) n->modified = NowFT();
    MarkDirty();
    UpdateMarginButton();
    PreviewRefresh();
}

// Yeni kenar notu (quote/prefix/suffix zaten sadeleştirilmiş olmalı)
static void AddMargin(const std::wstring& quote, const std::wstring& prefix, const std::wstring& suffix, uint32_t offset) {
    Note* n = FindNote(g_curId);
    if (!n) return;
    std::wstring q = Trim(quote);
    if (q.empty()) { MessageBoxW(g_hwnd, T(L"Önce metinde bir yer seçin."), APP_NAME, MB_ICONINFORMATION); return; }
    if (q.size() > 2000) q = q.substr(0, 2000);
    std::wstring text;
    if (!AskMarginText(q, text)) return;
    n = FindNote(g_curId);
    if (!n) return;
    Margin m;
    for (const Margin& x : n->margins) m.id = std::max(m.id, x.id);
    m.id++;
    m.quote = q;
    m.prefix = prefix.size() > 40 ? prefix.substr(prefix.size() - 40) : prefix;
    m.suffix = suffix.size() > 40 ? suffix.substr(0, 40) : suffix;
    m.offset = offset;
    m.text = text;
    m.created = m.modified = NowFT();
    n->margins.push_back(m);
    Layout();   // ilk kenar notu paneli açar
    if (!g_marginsOn) { g_marginsOn = true; SaveUiDword(L"Marginalia", 1); }
    MarginsChanged(n);
}

// Düzenleme ekranından: seçili metin ya da imlecin bulunduğu satır
static void AddMarginFromEditor() {
    if (!FindNote(g_curId)) return;
    CommitCurrent();
    std::wstring body = GetText(g_hBody);
    DWORD a = 0, b = 0;
    SendMessageW(g_hBody, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    a = std::min<DWORD>(a, (DWORD)body.size()); b = std::min<DWORD>(b, (DWORD)body.size());
    if (a == b) {
        while (a > 0 && body[a - 1] != L'\n') a--;
        while (b < body.size() && body[b] != L'\r' && body[b] != L'\n') b++;
    }
    std::wstring quote = Trim(NormWs(body.substr(a, b - a)));
    size_t pa = a > 80 ? a - 80 : 0;
    std::wstring pre = NormWs(body.substr(pa, a - pa));
    std::wstring suf = NormWs(body.substr(b, 80));
    if (!pre.empty() && pre.back() != L' ' && a > 0 && iswspace(body[a - 1])) pre += L' ';
    if (!suf.empty() && b < body.size() && iswspace(body[b]) && suf[0] != L' ') suf = L' ' + suf;
    uint32_t off = (uint32_t)NormWs(body.substr(0, a)).size();
    AddMargin(quote, pre, suf, off);
}

static void EditMargin(uint32_t id) {
    Note* n = FindNote(g_curId);
    Margin* m = FindMargin(n, id);
    if (!m) return;
    std::wstring text = m->text, quote = m->quote;
    if (!AskMarginText(quote, text)) return;
    n = FindNote(g_curId);
    m = FindMargin(n, id);
    if (!m) return;
    if (text != m->text) { m->text = text; m->modified = NowFT(); MarginsChanged(n); }
}
static void DeleteMargin(uint32_t id) {
    Note* n = FindNote(g_curId);
    if (!FindMargin(n, id)) return;
    if (MessageBoxW(g_hwnd, T(L"Bu kenar notu silinsin mi?"), APP_NAME, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
    n = FindNote(g_curId);
    if (!n) return;
    n->margins.erase(std::remove_if(n->margins.begin(), n->margins.end(), [id](const Margin& m) { return m.id == id; }), n->margins.end());
    MarginsChanged(n);
}
static void ToggleMarginResolved(uint32_t id) {
    Note* n = FindNote(g_curId);
    Margin* m = FindMargin(n, id);
    if (!m) return;
    m->resolved = !m->resolved;
    m->modified = NowFT();
    MarginsChanged(n);
}
// Düzenleme ekranında karta tıklanınca işaret edilen yeri seç
static void SelectMarginInEditor(uint32_t id) {
    Note* n = FindNote(g_curId);
    Margin* m = FindMargin(n, id);
    if (!m || g_preview) return;
    std::wstring body = GetText(g_hBody);
    size_t a, b;
    if (!MarginSourceRange(body, *m, a, b)) { MessageBeep(MB_ICONASTERISK); return; }
    SetFocus(g_hBody);
    SendMessageW(g_hBody, EM_SETSEL, a, b);
    SendMessageW(g_hBody, EM_SCROLLCARET, 0, 0);
}

static void ToggleMarginalia() {
    if (!(g_wvState == WV_PENDING || g_wvState == WV_READY)) {
        MessageBoxW(g_hwnd, T(L"Marginalia için Microsoft Edge WebView2 gerekir."), APP_NAME, MB_ICONINFORMATION);
        return;
    }
    if (SideVisible()) g_marginsOn = false;
    else { g_marginsOn = true; g_marginsPinned = true; }
    SaveUiDword(L"Marginalia", g_marginsOn ? 1 : 0);
    Layout();
    PreviewRefresh();
}

// Önizleme sayfasına gönderilecek kenar notu listesi (JSON)
static std::wstring MarginsJson(const Note* n, const std::wstring& body) {
    std::wstring j = L"[";
    if (n) {
        std::vector<size_t> map;
        std::wstring ns = NormWs(body, &map);
        bool first = true;
        for (const Margin& m : n->margins) {
            long pos = FindAnchorNorm(ns, m);
            if (!first) j += L",";
            first = false;
            j += L"{\"id\":" + std::to_wstring(m.id) +
                 L",\"quote\":\"" + JsonEsc(m.quote) +
                 L"\",\"prefix\":\"" + JsonEsc(m.prefix) +
                 L"\",\"suffix\":\"" + JsonEsc(m.suffix) +
                 L"\",\"offset\":" + std::to_wstring(m.offset) +
                 L",\"text\":\"" + JsonEsc(m.text) +
                 L"\",\"date\":\"" + FormatFT(m.created) +
                 L"\",\"edited\":\"" + (m.modified > m.created + 60 * FT_SECOND ? FormatFT(m.modified) : std::wstring()) +
                 L"\",\"resolved\":" + (m.resolved ? L"true" : L"false") +
                 L",\"srcPos\":" + std::to_wstring(pos) + L"}";
        }
    }
    return j + L"]";
}

static bool UseWebView() { return g_wvState == WV_PENDING || g_wvState == WV_READY; }

static void WvRender() {
    if (g_wvState != WV_READY || !g_wvPageReady || !g_wv) return;
    Note* n = FindNote(g_curId);
    std::wstring md = GetText(g_hBody);
    bool late = n && n->hasDue && n->due <= NowFT();
    std::wstring j = L"{\"id\":" + std::to_wstring(g_curId) +
                     L",\"kind\":\"" + KindCode(n ? n->kind : NK_MD) +
                     L"\",\"md\":\"" + JsonEsc(md) +
                     L"\",\"due\":\"" + (n && n->hasDue ? FormatFT(n->due) : std::wstring()) +
                     L"\",\"overdue\":" + (late ? L"true" : L"false") +
                     L",\"i18n\":{\"copy\":\"" + JsonEsc(T(L"Kopyala")) +
                     L"\",\"copied\":\"" + JsonEsc(T(L"Kopyalandı")) +
                     L"\",\"rem\":\"" + JsonEsc(T(L"Hatırlatma")) +
                     L"\",\"empty\":\"" + JsonEsc(T(L"Bu not henüz boş. Yazmak için Düzenle düğmesine basın.")) +
                     L"\",\"code\":\"" + JsonEsc(T(L"kod")) +
                     L"\",\"fmt\":\"" + JsonEsc(T(L"Biçimlendir")) +
                     L"\",\"madd\":\"" + JsonEsc(T(L"Kenar notu ekle")) +
                     L"\",\"medit\":\"" + JsonEsc(T(L"Düzenle")) +
                     L"\",\"mdel\":\"" + JsonEsc(T(L"Sil")) +
                     L"\",\"mres\":\"" + JsonEsc(T(L"Çözüldü")) +
                     L"\",\"mreopen\":\"" + JsonEsc(T(L"Yeniden aç")) +
                     L"\",\"mlost\":\"" + JsonEsc(T(L"İşaret ettiği yer bulunamadı")) +
                     L"\",\"mempty\":\"" + JsonEsc(T(L"Henüz kenar notu yok. Metinde bir yeri seçip Ctrl+Shift+M'ye basın.")) +
                     L"\",\"medited\":\"" + JsonEsc(T(L"düzenlendi")) + L"\"}" +
                     L",\"theme\":\"" + g_pal.css +
                     L"\",\"mode\":\"" + (g_preview ? L"preview" : L"side") +
                     L"\",\"side\":" + (SideVisible() ? L"true" : L"false") +
                     L",\"margins\":" + MarginsJson(n, md) + L"}";
    g_wv->PostWebMessageAsJson(j.c_str());
}

static void WvShow(bool on, bool focus = true) {
    if (g_wvCtl) {
        g_wvCtl->put_IsVisible(on ? TRUE : FALSE);
        if (on && focus) g_wvCtl->MoveFocus(0);
    }
}

static void WvSetBounds(const RECT& r) {
    g_wvRect = r;
    if (g_wvCtl) g_wvCtl->put_Bounds(r);
}

// Önizlemeyi (hangi motor varsa) güncelle
static void PreviewRefresh() {
    if (UseWebView()) { if (g_preview || SideVisible()) WvRender(); }
    else if (g_preview) RenderPreview();
    UpdateMarginButton();
}

static void WvFailed() {
    g_wvState = WV_FAILED;
    if (g_wvCtl) { g_wvCtl->Close(); g_wvCtl->Release(); g_wvCtl = nullptr; }
    if (g_wv) { g_wv->Release(); g_wv = nullptr; }
    if (g_preview) { RenderPreview(); ShowWindow(g_hPrev, SW_SHOW); }
    Layout();
}

// Önizlemedeki yapılacak kutusunu kaynakta işaretle / kaldır
static bool ToggleTaskInText(std::wstring& body, int index) {
    int count = 0;
    bool inFence = false;
    size_t p = 0;
    while (p <= body.size()) {
        size_t e = body.find(L'\n', p);
        size_t end = e == std::wstring::npos ? body.size() : e;
        size_t lineEnd = end;
        if (lineEnd > p && body[lineEnd - 1] == L'\r') lineEnd--;
        size_t q = p;
        while (q < lineEnd && (body[q] == L' ' || body[q] == L'\t')) q++;
        if (body.compare(q, 3, L"```") == 0 || body.compare(q, 3, L"~~~") == 0) inFence = !inFence;
        else if (!inFence) {
            while (q < lineEnd && (body[q] == L'>' || body[q] == L' ' || body[q] == L'\t')) q++;
            bool marker = false;
            if (q < lineEnd && (body[q] == L'-' || body[q] == L'*' || body[q] == L'+') && q + 1 < lineEnd && body[q + 1] == L' ') {
                q += 1; marker = true;
            } else {
                size_t d = q;
                while (d < lineEnd && iswdigit(body[d])) d++;
                if (d > q && d < lineEnd && (body[d] == L'.' || body[d] == L')') && d + 1 < lineEnd && body[d + 1] == L' ') { q = d + 1; marker = true; }
            }
            if (marker) {
                while (q < lineEnd && body[q] == L' ') q++;
                if (q + 2 < lineEnd && body[q] == L'[' &&
                    (body[q + 1] == L' ' || body[q + 1] == L'x' || body[q + 1] == L'X') && body[q + 2] == L']' &&
                    (q + 3 >= lineEnd || body[q + 3] == L' ' || body[q + 3] == L'\t')) {
                    if (count == index) {
                        body[q + 1] = body[q + 1] == L' ' ? L'x' : L' ';
                        return true;
                    }
                    count++;
                }
            }
        }
        if (e == std::wstring::npos) break;
        p = e + 1;
    }
    return false;
}

static void SetClipboardText(const std::wstring& t) {
    if (!OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (t.size() + 1) * sizeof(wchar_t));
    if (h) {
        wchar_t* p = (wchar_t*)GlobalLock(h);
        memcpy(p, t.c_str(), (t.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(h);
        if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
    }
    CloseClipboard();
}

// Panoya hem biçimli (CF_HTML) hem düz metin koyar: Word, Outlook ve Teams biçimliyi,
// Not Defteri gibi yerler düz metni alır.
static void SetClipboardHtml(const std::string& fragUtf8, const std::wstring& plain) {
    const char* pre = "<html><head><meta charset=\"utf-8\"></head><body><!--StartFragment-->";
    const char* post = "<!--EndFragment--></body></html>";
    char hdr[160];
    const int hlen = snprintf(hdr, sizeof(hdr), "Version:0.9\r\nStartHTML:%010d\r\nEndHTML:%010d\r\nStartFragment:%010d\r\nEndFragment:%010d\r\n", 0, 0, 0, 0);
    const size_t sh = hlen, sf = sh + strlen(pre), ef = sf + fragUtf8.size(), eh = ef + strlen(post);
    snprintf(hdr, sizeof(hdr), "Version:0.9\r\nStartHTML:%010d\r\nEndHTML:%010d\r\nStartFragment:%010d\r\nEndFragment:%010d\r\n", (int)sh, (int)eh, (int)sf, (int)ef);
    std::string all = std::string(hdr) + pre + fragUtf8 + post;
    if (!OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, all.size() + 1)) {
        memcpy(GlobalLock(h), all.c_str(), all.size() + 1);
        GlobalUnlock(h);
        if (!SetClipboardData(RegisterClipboardFormatW(L"HTML Format"), h)) GlobalFree(h);
    }
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (plain.size() + 1) * sizeof(wchar_t))) {
        memcpy(GlobalLock(h), plain.c_str(), (plain.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(h);
        if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
    }
    CloseClipboard();
}

static void FlashStatus(const std::wstring& msg) {
    g_flashMsg = msg;
    g_flashUntil = GetTickCount() + 4000;
    UpdateStatus();
    SetTimer(g_hwnd, TIMER_FLASH, 4100, NULL);
}

static void OpenUrl(std::wstring url);

// ---------------------------------------------------------------------
//  JSON / SQL biçimlendirme komutları
// ---------------------------------------------------------------------
static bool FormatPiece(bool sql, const std::wstring& in, std::wstring& out, bool showErr) {
    std::wstring t = Trim(in);
    if (t.empty()) return false;
    if (sql) { out = FormatSql(t); return !out.empty(); }
    JsonResult r = FormatJson(t, true);
    if (!r.ok) {
        if (showErr) {
            std::wstring m = Fmt(T(L"Geçersiz JSON (satır %1, sütun %2).\n\nİpucu: Biçimlendirmek istediğiniz kısmı seçin ya da ```json kod bloğu içine yazın."),
                                 std::to_wstring(r.line), std::to_wstring(r.col));
            MessageBoxW(g_hwnd, m.c_str(), APP_NAME, MB_ICONWARNING);
        }
        return false;
    }
    out = r.text;
    return true;
}
static void ReplaceBodyText(const std::wstring& nb) {
    SendMessageW(g_hBody, EM_SETSEL, 0, -1);
    SendMessageW(g_hBody, EM_REPLACESEL, TRUE, (LPARAM)nb.c_str());
    SendMessageW(g_hBody, EM_SETSEL, 0, 0);
    SendMessageW(g_hBody, EM_SCROLLCARET, 0, 0);
    CommitCurrent();
    MarkDirty();
    PreviewRefresh();
}
// Seçim varsa seçimi, notta ```json / ```sql blokları varsa onları, yoksa tüm notu biçimlendirir
static void FormatCommand(bool sql) {
    if (!FindNote(g_curId)) return;
    std::wstring body = GetText(g_hBody);
    std::wstring out;
    if (!g_preview && GetFocus() == g_hBody) {
        DWORD a = 0, b = 0;
        SendMessageW(g_hBody, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
        if (b > a && b <= body.size()) {
            if (FormatPiece(sql, body.substr(a, b - a), out, true)) {
                out = NormalizeNewlines(out);
                SendMessageW(g_hBody, EM_REPLACESEL, TRUE, (LPARAM)out.c_str());
                SendMessageW(g_hBody, EM_SETSEL, a, a + (DWORD)out.size());
            }
            return;
        }
    }
    std::vector<FenceBlock> hits;
    for (const FenceBlock& f : FindFences(body))
        if (sql ? LangIsSql(f.lang) : LangIsJson(f.lang)) hits.push_back(f);
    std::wstring nb = body;
    if (!hits.empty()) {
        bool errShown = false;
        for (size_t k = hits.size(); k-- > 0;) {
            const FenceBlock& f = hits[k];
            if (FormatPiece(sql, body.substr(f.start, f.end - f.start), out, !errShown))
                nb.replace(f.start, f.end - f.start, NormalizeNewlines(out));
            else if (!Trim(body.substr(f.start, f.end - f.start)).empty())
                errShown = true;
        }
    } else {
        if (Trim(body).empty()) { MessageBoxW(g_hwnd, T(L"Biçimlendirilecek metin yok."), APP_NAME, MB_ICONINFORMATION); return; }
        if (!FormatPiece(sql, body, out, true)) return;
        nb = NormalizeNewlines(out);
    }
    if (nb != body) ReplaceBodyText(nb);
}
// Önizlemedeki "Biçimlendir" düğmesi: json/sql bloklarından index'inci olanı biçimlendirir
static void FormatBlockAt(int index) {
    Note* cur = FindNote(g_curId);
    if (!cur || index < 0) return;
    if (cur->kind == NK_SQL || cur->kind == NK_JSON) { FormatCommand(cur->kind == NK_SQL); return; }
    std::wstring body = GetText(g_hBody);
    int k = 0;
    for (const FenceBlock& f : FindFences(body)) {
        bool js = LangIsJson(f.lang), sq = LangIsSql(f.lang);
        if (!js && !sq) continue;
        if (k++ != index) continue;
        std::wstring out;
        if (FormatPiece(sq, body.substr(f.start, f.end - f.start), out, true)) {
            std::wstring nb = body;
            nb.replace(f.start, f.end - f.start, NormalizeNewlines(out));
            if (nb != body) ReplaceBodyText(nb);
        }
        return;
    }
}

// ---------------------------------------------------------------------
//  HTML dışa aktarma. Sayfa önizlemedeki biçimle (tema, kod renkleri)
//  önizleme betiğinde üretilir; dış görseller burada indirilip
//  data: adresi olarak gömülür. Kenar notları ve betikler dahil edilmez.
// ---------------------------------------------------------------------
static std::wstring g_htmlExportPath;
static const size_t kMaxEmbedImage = 20u * 1024 * 1024;   // görsel başına üst sınır

static std::string Base64(const std::string& d) {
    static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o; o.reserve((d.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < d.size(); i += 3) {
        uint32_t v = ((uint8_t)d[i] << 16) | ((uint8_t)d[i + 1] << 8) | (uint8_t)d[i + 2];
        o += A[v >> 18]; o += A[(v >> 12) & 63]; o += A[(v >> 6) & 63]; o += A[v & 63];
    }
    if (i + 1 == d.size()) {
        uint32_t v = (uint8_t)d[i] << 16;
        o += A[v >> 18]; o += A[(v >> 12) & 63]; o += "==";
    } else if (i + 2 == d.size()) {
        uint32_t v = ((uint8_t)d[i] << 16) | ((uint8_t)d[i + 1] << 8);
        o += A[v >> 18]; o += A[(v >> 12) & 63]; o += A[(v >> 6) & 63]; o += '=';
    }
    return o;
}

// Dosyanın ilk baytlarından görsel türünü bulur
static std::string SniffImage(const std::string& d) {
    auto starts = [&](const char* m, size_t n, size_t off = 0) { return d.size() >= off + n && memcmp(d.data() + off, m, n) == 0; };
    if (starts("\x89PNG\r\n\x1a\n", 8)) return "image/png";
    if (starts("\xff\xd8\xff", 3)) return "image/jpeg";
    if (starts("GIF87a", 6) || starts("GIF89a", 6)) return "image/gif";
    if (starts("RIFF", 4) && starts("WEBP", 4, 8)) return "image/webp";
    if (starts("ftypavif", 8, 4)) return "image/avif";
    if (starts("BM", 2)) return "image/bmp";
    if (starts("\0\0\1\0", 4)) return "image/x-icon";
    return std::string();
}

static bool FetchImage(HINTERNET inet, const std::wstring& url, std::string& data, std::string& mime) {
    data.clear(); mime.clear();
    HINTERNET h = InternetOpenUrlW(inet, url.c_str(), NULL, 0,
        INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_NO_UI | INTERNET_FLAG_NO_AUTH, 0);
    if (!h) return false;
    DWORD code = 0, sz = sizeof(code);
    bool ok = HttpQueryInfoW(h, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &sz, NULL) && code == 200;
    DWORD len = 0; sz = sizeof(len);
    if (ok && HttpQueryInfoW(h, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &len, &sz, NULL) && len > kMaxEmbedImage) ok = false;
    wchar_t ct[256] = L""; sz = sizeof(ct);
    if (ok && HttpQueryInfoW(h, HTTP_QUERY_CONTENT_TYPE, ct, &sz, NULL)) {
        for (const wchar_t* p = ct; *p && *p != L';'; p++) {
            wchar_t c = towlower(*p);
            if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'/' || c == L'+' || c == L'-' || c == L'.') mime += (char)c;
        }
    }
    std::vector<char> buf(64 * 1024);
    while (ok) {
        DWORD rd = 0;
        if (!InternetReadFile(h, buf.data(), (DWORD)buf.size(), &rd)) { ok = false; break; }
        if (!rd) break;
        if (data.size() + rd > kMaxEmbedImage) { ok = false; break; }
        data.append(buf.data(), rd);
    }
    InternetCloseHandle(h);
    if (!ok || data.empty()) return false;
    std::string sniff = SniffImage(data);
    if (!sniff.empty()) mime = sniff;
    else if (mime != "image/svg+xml") return false;   // görsel olmayan yanıt gömülmez
    return true;
}

static bool HtmlExportAvailable() { return g_wvState == WV_READY && g_wvPageReady && g_wv; }

static void StartHtmlExport(const Note& n, const std::wstring& path) {
    if (g_wvState != WV_READY || !g_wvPageReady || !g_wv) {
        MessageBoxW(g_hwnd, T(L"HTML olarak dışa aktarmak için WebView2 önizlemesi gerekir."), APP_NAME, MB_ICONINFORMATION);
        return;
    }
    static const wchar_t* LC[LNG_COUNT] = { L"tr", L"en", L"de", L"it", L"fr", L"es", L"pt" };
    g_htmlExportPath = path;
    std::wstring j = std::wstring(L"{\"cmd\":\"export\",\"kind\":\"") + KindCode(n.kind) + L"\",\"md\":\"" + JsonEsc(n.body) +
                     L"\",\"title\":\"" + JsonEsc(DisplayTitle(n)) +
                     L"\",\"theme\":\"" + g_pal.css +
                     L"\",\"lang\":\"" + LC[g_lang] +
                     L"\",\"i18n\":{\"code\":\"" + JsonEsc(T(L"kod")) + L"\"}}";
    g_wv->PostWebMessageAsJson(j.c_str());
}

// Zengin metin olarak kopyala: not (ya da düzenleyicideki seçim) önizlemede
// satır içi biçimli HTML'e çevrilir ve panoya düz metinle birlikte konur.
static std::wstring g_richPlain;
static void CopyRich() {
    const Note* n = FindNote(g_curId);
    if (!n) return;
    std::wstring md = n->body;
    if (!g_preview && GetFocus() == g_hBody) {
        std::wstring body = GetText(g_hBody);
        DWORD a = 0, b = 0;
        SendMessageW(g_hBody, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
        if (b > a && b <= body.size()) md = body.substr(a, b - a);
    }
    g_richPlain = NormalizeNewlines(md);
    if (!HtmlExportAvailable()) {
        SetClipboardText(g_richPlain);
        FlashStatus(T(L"Önizleme kullanılamadığı için düz metin kopyalandı."));
        return;
    }
    std::wstring j = std::wstring(L"{\"cmd\":\"richcopy\",\"kind\":\"") + KindCode(n->kind) + L"\",\"md\":\"" + JsonEsc(md) + L"\"}";
    g_wv->PostWebMessageAsJson(j.c_str());
}

// ---------------------------------------------------------------------
//  PDF dışa aktarma: önizleme sayfası yazdırma görünümüyle (açık tema,
//  kenar notları ve düğmeler gizli) WebView2'nin PrintToPdf'i ile basılır.
// ---------------------------------------------------------------------
static std::wstring g_pdfPath, g_pdfTitle;

// WebView2'nin boş alan rengi (sayfanın boyamadığı yer, PDF'te kenar boşlukları)
static void WvSetBackground(COLORREF c) {
    ICoreWebView2Controller2* c2 = nullptr;
    if (g_wvCtl && SUCCEEDED(g_wvCtl->QueryInterface(IID_WvController2, (void**)&c2)) && c2) {
        WvColor bg = { 255, GetRValue(c), GetGValue(c), GetBValue(c) };
        c2->put_DefaultBackgroundColor(bg);
        c2->Release();
    }
}
static bool g_pdfBusy = false;

static bool PdfExportAvailable() {
    if (!g_wvEnv6 || !g_wv) return false;
    ICoreWebView2_7* w7 = nullptr;
    if (FAILED(g_wv->QueryInterface(IID_WvWebView7, (void**)&w7)) || !w7) return false;
    w7->Release();
    return true;
}

static void StartPdfExport(const Note& n, const std::wstring& path) {
    if (g_pdfBusy || !HtmlExportAvailable()) return;
    g_pdfBusy = true;
    g_pdfPath = path;
    g_pdfTitle = DisplayTitle(n);
    bool late = n.hasDue && n.due <= NowFT();
    std::wstring j = std::wstring(L"{\"cmd\":\"print\",\"kind\":\"") + KindCode(n.kind) + L"\",\"md\":\"" + JsonEsc(n.body) +
                     L"\",\"due\":\"" + (n.hasDue ? FormatFT(n.due) : std::wstring()) +
                     L"\",\"overdue\":" + (late ? L"true" : L"false") + L"}";
    g_wv->PostWebMessageAsJson(j.c_str());
    SetCursor(LoadCursorW(NULL, IDC_WAIT));
}

static void PdfDone(bool ok) {
    g_pdfBusy = false;
    WvSetBackground(g_pal.edit);
    g_pdfPath.clear();
    WvRender();   // önizlemeyi eski hâline getir
    if (!ok) MessageBoxW(g_hwnd, T(L"PDF oluşturulamadı."), APP_NAME, MB_ICONERROR);
}

// Sayfa yazdırmaya hazır (görseller yüklendi ya da süre doldu)
static void PrintPdfNow() {
    if (!g_pdfBusy || g_pdfPath.empty()) return;
    ICoreWebView2_7* w7 = nullptr;
    ICoreWebView2PrintSettings* ps = nullptr;
    if (!g_wv || FAILED(g_wv->QueryInterface(IID_WvWebView7, (void**)&w7)) || !w7) { PdfDone(false); return; }
    if (g_wvEnv6 && SUCCEEDED(g_wvEnv6->CreatePrintSettings(&ps)) && ps) {
        // Edge'in yazdır penceresindeki ayarlar: A4, dikey, varsayılan kenar (1 cm),
        // %66 ölçek, üst/alt bilgi yok, arka plan grafikleri açık
        ps->put_Orientation(0);
        ps->put_PageWidth(8.27);                // A4 (inç)
        ps->put_PageHeight(11.69);
        ps->put_MarginTop(0.4);  ps->put_MarginBottom(0.4);
        ps->put_MarginLeft(0.4); ps->put_MarginRight(0.4);
        ps->put_ScaleFactor(0.66);
        ps->put_ShouldPrintBackgrounds(TRUE);
        ps->put_ShouldPrintSelectionOnly(FALSE);
        ps->put_ShouldPrintHeaderAndFooter(FALSE);
    }
    PrintToPdfH* h = new PrintToPdfH([](HRESULT hr, BOOL ok) -> HRESULT {
        PdfDone(SUCCEEDED(hr) && ok);
        return S_OK;
    });
    WvSetBackground(RGB(255, 255, 255));   // kenar boşlukları beyaz olsun
    HRESULT hr = w7->PrintToPdf(g_pdfPath.c_str(), ps, h);
    h->Release();
    if (ps) ps->Release();
    w7->Release();
    if (FAILED(hr)) PdfDone(false);
}

// Önizlemeden gelen sayfa: ilk satır görsel sayısı, sonra her satıra bir adres, ardından HTML
static void FinishHtmlExport(const std::wstring& msg) {
    std::wstring path; path.swap(g_htmlExportPath);
    if (path.empty()) return;
    size_t p = msg.find(L'\n');
    if (p == std::wstring::npos) return;
    int count = _wtoi(msg.substr(0, p).c_str());
    std::vector<std::wstring> urls;
    for (int i = 0; i < count && p != std::wstring::npos; i++) {
        size_t e = msg.find(L'\n', p + 1);
        if (e == std::wstring::npos) return;
        urls.push_back(msg.substr(p + 1, e - p - 1));
        p = e;
    }
    std::string html = ToUtf8(msg.substr(p + 1));

    HCURSOR old = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    std::vector<std::string> repl(urls.size());
    int embedded = 0;
    if (!urls.empty()) {
        HINTERNET inet = InternetOpenW(L"CellaTabula", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
        if (inet) {
            DWORD to = 15000;
            InternetSetOptionW(inet, INTERNET_OPTION_CONNECT_TIMEOUT, &to, sizeof(to));
            InternetSetOptionW(inet, INTERNET_OPTION_RECEIVE_TIMEOUT, &to, sizeof(to));
        }
        ULONGLONG start = GetTickCount64();
        std::string data, mime;
        for (size_t i = 0; i < urls.size(); i++) {
            if (inet && GetTickCount64() - start < 120000 && FetchImage(inet, urls[i], data, mime)) {
                repl[i] = "data:" + mime + ";base64," + Base64(data);
                embedded++;
            } else {
                // Gömülemeyen görsel dış bağlantı olarak kalır
                for (char c : ToUtf8(urls[i])) {
                    if (c == '&') repl[i] += "&amp;"; else if (c == '"') repl[i] += "&quot;";
                    else if (c == '<') repl[i] += "&lt;"; else if (c == '>') repl[i] += "&gt;"; else repl[i] += c;
                }
            }
        }
        if (inet) InternetCloseHandle(inet);
    }
    std::string out; out.reserve(html.size());
    static const char tag[] = "src=\"ctimg:";
    size_t q = 0;
    for (;;) {
        size_t f = html.find(tag, q);
        if (f == std::string::npos) { out.append(html, q, std::string::npos); break; }
        size_t num = f + sizeof(tag) - 1, e = num;
        while (e < html.size() && html[e] >= '0' && html[e] <= '9') e++;
        size_t k = e > num ? (size_t)atoi(html.substr(num, e - num).c_str()) : (size_t)-1;
        if (e < html.size() && html[e] == '"' && k < repl.size()) {
            out.append(html, q, f - q);
            out += "src=\"" + repl[k] + "\"";
            q = e + 1;
        } else {
            out.append(html, q, num - q);
            q = num;
        }
    }
    SetCursor(old);
    if (!WriteFileAll(path, out.data(), out.size())) {
        MessageBoxW(g_hwnd, T(L"Dosya yazılamadı."), APP_NAME, MB_ICONERROR);
        return;
    }
    if (!urls.empty()) {
        std::wstring m = Fmt(T(L"%1 görselden %2 tanesi sayfaya gömüldü."), std::to_wstring(urls.size()), std::to_wstring(embedded));
        if (embedded < (int)urls.size()) m += L"\n" + std::wstring(T(L"Gömülemeyen görseller bağlantı olarak kaldı."));
        MessageBoxW(g_hwnd, m.c_str(), APP_NAME, MB_ICONINFORMATION);
    }
}

static void WvOnMessage(const std::wstring& m) {
    if (m.find(L'\x1f') != std::wstring::npos) {   // Marginalia mesajları: tür \x1f alan \x1f ...
        std::vector<std::wstring> f;
        size_t p = 0;
        for (;;) {
            size_t e = m.find(L'\x1f', p);
            f.push_back(m.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p));
            if (e == std::wstring::npos) break;
            p = e + 1;
        }
        const std::wstring& k = f[0];
        uint32_t id = f.size() > 1 ? (uint32_t)wcstoul(f[1].c_str(), NULL, 10) : 0;
        if (k == L"madd") {
            if (f.size() < 5 || Trim(f[1]).empty()) { MessageBoxW(g_hwnd, T(L"Önce metinde bir yer seçin."), APP_NAME, MB_ICONINFORMATION); return; }
            AddMargin(f[1], f[2], f[3], (uint32_t)wcstoul(f[4].c_str(), NULL, 10));
        }
        else if (k == L"medit") EditMargin(id);
        else if (k == L"mdel") DeleteMargin(id);
        else if (k == L"mres") ToggleMarginResolved(id);
        else if (k == L"mclick") SelectMarginInEditor(id);
        return;
    }
    size_t nl = m.find(L'\n');
    std::wstring kind = m.substr(0, nl), arg = nl == std::wstring::npos ? std::wstring() : m.substr(nl + 1);
    if (kind == L"ready") {
        g_wvPageReady = true;
        // Matematik (KaTeX) kabuğu büyütmemek için sayfa açıldıktan sonra bir kez gönderilir
        std::string kjs = LoadResText(IDR_KATEXJS), kcss = LoadResText(IDR_KATEXCSS);
        if (!kjs.empty() && !kcss.empty()) {
            std::wstring j = L"{\"cmd\":\"katex\",\"js\":\"" + JsonEsc(FromUtf8(kjs.data(), kjs.size())) +
                             L"\",\"css\":\"" + JsonEsc(FromUtf8(kcss.data(), kcss.size())) + L"\"}";
            g_wv->PostWebMessageAsJson(j.c_str());
        }
        WvRender();
    } else if (kind == L"link") {
        OpenUrl(arg);
    } else if (kind == L"copy") {
        SetClipboardText(NormalizeNewlines(arg));
    } else if (kind == L"fmt") {
        FormatBlockAt(_wtoi(arg.c_str()));
    } else if (kind == L"pdfready") {
        PrintPdfNow();
    } else if (kind == L"richcopy") {
        std::string u = ToUtf8(arg);
        SetClipboardHtml(u, g_richPlain);
        FlashStatus(T(L"Biçimiyle kopyalandı. Word, Outlook ya da Teams'e yapıştırabilirsiniz."));
    } else if (kind == L"exphtml") {
        FinishHtmlExport(arg);
    } else if (kind == L"task") {
        if (!FindNote(g_curId)) return;
        std::wstring body = GetText(g_hBody);
        if (ToggleTaskInText(body, _wtoi(arg.c_str()))) {
            SetWindowTextW(g_hBody, body.c_str());   // EN_CHANGE -> kaydedilir
            CommitCurrent();
            MarkDirty();
        }
        WvRender();
    }
}

static std::wstring LocalDataDir() {
    std::wstring exeDir = DirOf(ExePath());
    if (FileExists(exeDir + L"\\portable") || FileExists(exeDir + L"\\portable.txt")) return g_dataDir;
    wchar_t p[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, p))) {
        std::wstring d = std::wstring(p) + L"\\KisiselNotDefteri";
        CreateDirectoryW(d.c_str(), NULL);
        return d;
    }
    return g_dataDir;
}

static HMODULE LoadWebView2Loader() {
    // Güvenlik: exe'nin yanındaki bir DLL'e güvenilmez (DLL yerleştirme saldırısı).
    // Yalnızca exe'ye gömülü, Microsoft imzalı kopya kullanılır ve yüklemeden önce içeriği doğrulanır.
    std::string dll = LoadResText(IDR_WV2LOADER);
    if (dll.empty()) return NULL;
    std::wstring path = LocalDataDir() + L"\\WebView2Loader.dll";
    std::vector<BYTE> cur;
    if (!ReadFileAll(path, cur) || cur.size() != dll.size() || memcmp(cur.data(), dll.data(), dll.size()) != 0)
        WriteFileAll(path, dll.data(), dll.size());
    std::vector<BYTE> chk;
    if (!ReadFileAll(path, chk) || chk.size() != dll.size() || memcmp(chk.data(), dll.data(), dll.size()) != 0) return NULL;
    return LoadLibraryExW(path.c_str(), NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
}

static std::wstring BuildPreviewShell() {
    std::string html = LoadResText(IDR_PREVIEW);
    auto put = [&](const char* ph, int id) {
        std::string js = LoadResText(id);
        size_t k = 0;
        while ((k = js.find("</script", k)) != std::string::npos) { js.replace(k, 8, "<\\/script"); k += 9; }
        size_t pos = html.find(ph);
        if (pos != std::string::npos) html.replace(pos, strlen(ph), js);
    };
    put("/*MARKED*/", IDR_MARKED);
    put("/*PURIFY*/", IDR_PURIFY);
    put("/*HLJS*/", IDR_HLJS);
    return FromUtf8(html.data(), html.size());
}

static int WvAccelCommand(UINT vk) {
    bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0, alt = GetKeyState(VK_MENU) < 0;
    if (alt) return 0;
    if (!ctrl && vk == VK_F5) return IDM_PREVIEW;
    if (ctrl && shift && vk == 'M') return IDM_MADD;
    if (!ctrl && !shift && vk == VK_F7) return IDM_MTOGGLE;
    if (ctrl && shift && vk == 'J') return IDM_FMTJSON;
    if (ctrl && shift && vk == 'Q') return IDM_FMTSQL;
    if (ctrl && shift && vk == 'F') return IDM_FIND;
    if (ctrl && shift && vk == 'E') return IDM_EXPORTHTML;
    if (ctrl && shift && vk == 'D') return IDM_EXPORTPDF;
    if (ctrl && shift && vk == 'C') return IDM_COPYRICH;
    if (!ctrl && vk == VK_F3) return shift ? IDM_FINDPREV : IDM_FINDNEXT;
    if (!ctrl || shift) return 0;
    switch (vk) {
    case 'N': return IDM_NEW;    case 'S': return IDM_SAVE;  case 'O': return IDM_IMPORT;
    case 'E': return IDM_EXPORT; case 'L': return IDM_LOCK;  case 'P': return IDM_PREVIEW;
    case 'F': return IDM_FINDDLG; case 'Q': return IDM_EXIT;  case 'R': return -1;
    }
    return 0;
}

static void WvOnController(ICoreWebView2Controller* ctl) {
    g_wvCtl = ctl;
    g_wvCtl->AddRef();
    if (FAILED(g_wvCtl->get_CoreWebView2(&g_wv)) || !g_wv) { WvFailed(); return; }

    ICoreWebView2Controller2* c2 = nullptr;
    if (SUCCEEDED(g_wvCtl->QueryInterface(IID_WvController2, (void**)&c2)) && c2) {
        WvColor bg = { 255, GetRValue(g_pal.edit), GetGValue(g_pal.edit), GetBValue(g_pal.edit) };
        c2->put_DefaultBackgroundColor(bg);
        c2->Release();
    }
    ICoreWebView2Settings* st = nullptr;
    if (SUCCEEDED(g_wv->get_Settings(&st)) && st) {
        st->put_IsScriptEnabled(TRUE);
        st->put_IsWebMessageEnabled(TRUE);
        st->put_AreDefaultScriptDialogsEnabled(FALSE);
        st->put_IsStatusBarEnabled(FALSE);
        st->put_AreDevToolsEnabled(FALSE);
        st->put_AreHostObjectsAllowed(FALSE);
        st->put_IsZoomControlEnabled(TRUE);
        st->put_IsBuiltInErrorPageEnabled(FALSE);
        st->Release();
    }
    KEvToken tok;
    NavStartingH* nav = new NavStartingH([](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
        LPWSTR uri = nullptr;
        if (SUCCEEDED(a->get_Uri(&uri)) && uri) {
            std::wstring u = uri;
            CoTaskMemFree(uri);
            if (!(StartsWith(u, L"about:") || StartsWith(u, L"data:"))) {
                a->put_Cancel(TRUE);
                OpenUrl(u);
            }
        }
        return S_OK;
    });
    g_wv->add_NavigationStarting(nav, &tok); nav->Release();

    NewWindowH* nw = new NewWindowH([](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) -> HRESULT {
        a->put_Handled(TRUE);
        LPWSTR uri = nullptr;
        if (SUCCEEDED(a->get_Uri(&uri)) && uri) { std::wstring u = uri; CoTaskMemFree(uri); OpenUrl(u); }
        return S_OK;
    });
    g_wv->add_NewWindowRequested(nw, &tok); nw->Release();

    WebMessageH* wm = new WebMessageH([](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) -> HRESULT {
        LPWSTR s = nullptr;
        if (SUCCEEDED(a->TryGetWebMessageAsString(&s)) && s) { std::wstring m = s; CoTaskMemFree(s); WvOnMessage(m); }
        return S_OK;
    });
    g_wv->add_WebMessageReceived(wm, &tok); wm->Release();

    AccelKeyH* ak = new AccelKeyH([](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* a) -> HRESULT {
        int kind = -1; UINT vk = 0;
        a->get_KeyEventKind(&kind);
        a->get_VirtualKey(&vk);
        if (kind != 0) return S_OK;   // yalnız KEY_DOWN
        int cmd = WvAccelCommand(vk);
        if (cmd) {
            a->put_Handled(TRUE);
            if (cmd > 0) PostMessageW(g_hwnd, WM_COMMAND, MAKEWPARAM(cmd, 1), 0);
        }
        return S_OK;
    });
    g_wvCtl->add_AcceleratorKeyPressed(ak, &tok); ak->Release();

    g_wvCtl->put_Bounds(g_wvRect);
    g_wvState = WV_READY;
    Layout();
    std::wstring shell = BuildPreviewShell();
    if (shell.empty() || FAILED(g_wv->NavigateToString(shell.c_str()))) { WvFailed(); return; }
    if (g_preview) ShowWindow(g_hPrev, SW_HIDE);
}

static void InitWebView() {
    HMODULE h = LoadWebView2Loader();
    PFN_CreateWvEnv create = h ? (PFN_CreateWvEnv)(void*)GetProcAddress(h, "CreateCoreWebView2EnvironmentWithOptions") : nullptr;
    if (!create) { g_wvState = WV_FAILED; return; }
    g_wvState = WV_PENDING;
    std::wstring udf = LocalDataDir() + L"\\WebView2";
    EnvCompletedH* eh = new EnvCompletedH([](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
        if (FAILED(hr) || !env) { WvFailed(); return S_OK; }
        if (!g_wvEnv6) env->QueryInterface(IID_WvEnv6, (void**)&g_wvEnv6);
        CtlCompletedH* ch = new CtlCompletedH([](HRESULT hr2, ICoreWebView2Controller* ctl) -> HRESULT {
            if (FAILED(hr2) || !ctl) { WvFailed(); return S_OK; }
            WvOnController(ctl);
            return S_OK;
        });
        HRESULT r = env->CreateCoreWebView2Controller(g_hwnd, ch);
        ch->Release();
        if (FAILED(r)) WvFailed();
        return S_OK;
    });
    HRESULT hr = create(NULL, udf.c_str(), NULL, eh);
    eh->Release();
    if (FAILED(hr)) g_wvState = WV_FAILED;
}

static void WvShutdown() {
    if (g_wvCtl) { g_wvCtl->Close(); g_wvCtl->Release(); g_wvCtl = nullptr; }
    if (g_wv) { g_wv->Release(); g_wv = nullptr; }
}

// ---------------------------------------------------------------------
//  Akıllı yapıştırma: satır sonlarını düzeltir, biçimli (HTML) içeriği
//  Markdown'a çevirir.
// ---------------------------------------------------------------------
static std::wstring LowerAscii(std::wstring s) { for (wchar_t& c : s) if (c >= L'A' && c <= L'Z') c = c - L'A' + L'a'; return s; }

static std::wstring HtmlDecode(const std::wstring& s) {
    if (s.find(L'&') == std::wstring::npos) return s;
    static const struct { const wchar_t* n; wchar_t c; } ents[] = {
        { L"amp", L'&' }, { L"lt", L'<' }, { L"gt", L'>' }, { L"quot", L'"' }, { L"apos", L'\'' }, { L"nbsp", L' ' },
        { L"mdash", 0x2014 }, { L"ndash", 0x2013 }, { L"hellip", 0x2026 }, { L"rsquo", 0x2019 }, { L"lsquo", 0x2018 },
        { L"ldquo", 0x201C }, { L"rdquo", 0x201D }, { L"copy", 0xA9 }, { L"reg", 0xAE }, { L"bull", 0x2022 },
        { L"middot", 0xB7 }, { L"times", 0xD7 }, { L"rarr", 0x2192 }, { L"larr", 0x2190 }, { L"euro", 0x20AC },
    };
    std::wstring o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == L'&') {
            size_t semi = s.find(L';', i + 1);
            if (semi != std::wstring::npos && semi - i <= 10) {
                std::wstring e = s.substr(i + 1, semi - i - 1);
                bool ok = false;
                if (!e.empty() && e[0] == L'#') {
                    unsigned long v = (e.size() > 1 && (e[1] == L'x' || e[1] == L'X')) ? wcstoul(e.c_str() + 2, NULL, 16) : wcstoul(e.c_str() + 1, NULL, 10);
                    if (v == 0xA0) v = L' ';
                    if (v > 0 && v < 0x10000) { o += (wchar_t)v; ok = true; }
                    else if (v >= 0x10000 && v <= 0x10FFFF) { v -= 0x10000; o += (wchar_t)(0xD800 + (v >> 10)); o += (wchar_t)(0xDC00 + (v & 0x3FF)); ok = true; }
                } else {
                    for (auto& en : ents) if (e == en.n) { o += en.c; ok = true; break; }
                }
                if (ok) { i = semi; continue; }
            }
        }
        o += s[i] == 0xA0 ? L' ' : s[i];
    }
    return o;
}

static std::wstring GetAttr(const std::wstring& attrs, const wchar_t* name) {
    std::wstring low = LowerAscii(attrs), n = name;
    size_t p = 0;
    while ((p = low.find(n, p)) != std::wstring::npos) {
        bool startOk = p == 0 || iswspace(low[p - 1]);
        size_t q = p + n.size();
        while (q < low.size() && iswspace(low[q])) q++;
        if (startOk && q < low.size() && low[q] == L'=') {
            q++;
            while (q < low.size() && iswspace(low[q])) q++;
            if (q < attrs.size() && (attrs[q] == L'"' || attrs[q] == L'\'')) {
                size_t e = attrs.find(attrs[q], q + 1);
                return HtmlDecode(attrs.substr(q + 1, e == std::wstring::npos ? std::wstring::npos : e - q - 1));
            }
            size_t e = q;
            while (e < attrs.size() && !iswspace(attrs[e]) && attrs[e] != L'>') e++;
            return HtmlDecode(attrs.substr(q, e - q));
        }
        size_t q0 = p + n.size();
        if (startOk && (q >= low.size() || low[q] != L'=') &&
            (q0 >= low.size() || iswspace(low[q0]) || low[q0] == L'/' || low[q0] == L'>'))
            return name;   // değersiz öznitelik (ör. checked)
        p++;
    }
    return std::wstring();
}

static std::wstring StripTags(const std::wstring& s) {
    std::wstring o;
    bool in = false;
    for (wchar_t c : s) { if (c == L'<') in = true; else if (c == L'>') in = false; else if (!in) o += c; }
    return HtmlDecode(o);
}

struct HtmlToMd {
    std::vector<std::wstring> bufs{ std::wstring() };
    struct List { bool ordered; int n; };
    std::vector<List> lists;
    std::vector<std::wstring> hrefs;
    std::vector<std::wstring> row;
    bool rowHasCells = false;
    int rowsDone = 0;
    int skip = 0;
    int cellDepth = 0;
    bool displayMath = false;

    std::wstring& out() { return bufs.back(); }
    void push() { bufs.emplace_back(); }
    std::wstring pop() { std::wstring s = bufs.back(); if (bufs.size() > 1) bufs.pop_back(); else bufs.back().clear(); return s; }
    void nl() {
        std::wstring& o = out();
        while (!o.empty() && o.back() == L' ') o.pop_back();
        if (!o.empty() && o.back() != L'\n') o += L'\n';
    }
    void blank() {
        if (cellDepth) { if (!out().empty() && out().back() != L' ') out() += L' '; return; }
        nl();
        std::wstring& o = out();
        if (!o.empty() && !(o.size() >= 2 && o[o.size() - 2] == L'\n')) o += L'\n';
    }
    void text(const std::wstring& t) {
        std::wstring& o = out();
        for (wchar_t c : t) {
            if (c == L'\r' || c == L'\n' || c == L'\t' || c == L' ') {
                if (!o.empty() && o.back() != L' ' && o.back() != L'\n') o += L' ';
            } else o += c;
        }
    }
    std::wstring indent() {
        std::wstring s;
        for (size_t k = 0; k + 1 < lists.size(); k++) s += lists[k].ordered ? L"   " : L"  ";
        return s;
    }
    void wrapInline(const std::wstring& c, const wchar_t* mk) {
        size_t a = 0, b = c.size();
        while (a < b && c[a] == L' ') a++;
        while (b > a && (c[b - 1] == L' ' || c[b - 1] == L'\n')) b--;
        if (a == b) { out() += c; return; }
        out() += c.substr(0, a) + mk + c.substr(a, b - a) + mk + (b < c.size() ? L" " : L"");
    }

    void openTag(const std::wstring& tag, const std::wstring& attrs) {
        if (tag == L"script" || tag == L"style" || tag == L"head" || tag == L"title" || tag == L"button" ||
            tag == L"svg" || tag == L"noscript" || tag == L"template" || tag == L"select") { skip++; return; }
        if (skip) return;
        if (tag.size() == 2 && tag[0] == L'h' && tag[1] >= L'1' && tag[1] <= L'6') { blank(); push(); return; }
        if (tag == L"p") { if (lists.empty()) blank(); return; }
        if (tag == L"div" || tag == L"section" || tag == L"article" || tag == L"header" || tag == L"footer" ||
            tag == L"dt" || tag == L"dd" || tag == L"figure") { if (lists.empty()) nl(); return; }
        if (tag == L"br") { if (cellDepth) out() += L' '; else { nl(); if (!lists.empty()) out() += indent() + L"  "; } return; }
        if (tag == L"hr") { blank(); out() += L"---"; blank(); return; }
        if (tag == L"strong" || tag == L"b" || tag == L"em" || tag == L"i" || tag == L"del" || tag == L"s" ||
            tag == L"strike" || tag == L"code") { push(); return; }
        if (tag == L"a") { hrefs.push_back(GetAttr(attrs, L"href")); push(); return; }
        if (tag == L"img") {
            std::wstring src = GetAttr(attrs, L"src"), alt = GetAttr(attrs, L"alt");
            if (!src.empty() && !StartsWith(src, L"data:")) out() += L"![" + alt + L"](" + src + L")";
            else if (!alt.empty()) text(alt);
            return;
        }
        if (tag == L"ul" || tag == L"ol") {
            if (lists.empty()) blank(); else nl();
            List l; l.ordered = tag == L"ol";
            std::wstring st = GetAttr(attrs, L"start");
            l.n = st.empty() ? 1 : std::max(1, _wtoi(st.c_str()));
            lists.push_back(l);
            return;
        }
        if (tag == L"li") {
            nl();
            if (lists.empty()) { out() += L"- "; return; }
            List& l = lists.back();
            out() += indent() + (l.ordered ? std::to_wstring(l.n++) + L". " : std::wstring(L"- "));
            return;
        }
        if (tag == L"input") {
            if (LowerAscii(GetAttr(attrs, L"type")) == L"checkbox")
                out() += GetAttr(attrs, L"checked").empty() ? L"[ ] " : L"[x] ";
            return;
        }
        if (tag == L"blockquote") { blank(); push(); return; }
        if (tag == L"table") { blank(); rowsDone = 0; return; }
        if (tag == L"tr") { row.clear(); rowHasCells = false; return; }
        if (tag == L"th" || tag == L"td") { push(); cellDepth++; return; }
    }

    void closeTag(const std::wstring& tag) {
        if (tag == L"script" || tag == L"style" || tag == L"head" || tag == L"title" || tag == L"button" ||
            tag == L"svg" || tag == L"noscript" || tag == L"template" || tag == L"select") { if (skip) skip--; return; }
        if (skip) return;
        if (tag.size() == 2 && tag[0] == L'h' && tag[1] >= L'1' && tag[1] <= L'6') {
            std::wstring t = Trim(pop());
            for (wchar_t& c : t) if (c == L'\n') c = L' ';
            if (!t.empty()) { out() += std::wstring(tag[1] - L'0', L'#') + L" " + t; }
            blank();
            return;
        }
        if (tag == L"p") { if (lists.empty()) blank(); return; }
        if (tag == L"div" || tag == L"section" || tag == L"article" || tag == L"header" || tag == L"footer" ||
            tag == L"dt" || tag == L"dd" || tag == L"figure") { if (lists.empty()) nl(); return; }
        if (tag == L"strong" || tag == L"b") { wrapInline(pop(), L"**"); return; }
        if (tag == L"em" || tag == L"i") { wrapInline(pop(), L"*"); return; }
        if (tag == L"del" || tag == L"s" || tag == L"strike") { wrapInline(pop(), L"~~"); return; }
        if (tag == L"code") {
            std::wstring c = Trim(pop());
            if (!c.empty()) out() += (c.find(L'`') != std::wstring::npos ? L"`` " + c + L" ``" : L"`" + c + L"`");
            return;
        }
        if (tag == L"a") {
            std::wstring t = Trim(pop());
            std::wstring h = hrefs.empty() ? std::wstring() : hrefs.back();
            if (!hrefs.empty()) hrefs.pop_back();
            if (t.empty()) return;
            if (h.empty() || StartsWith(LowerAscii(h), L"javascript:") || h[0] == L'#') text(t);
            else out() += L"[" + t + L"](" + h + L")";
            return;
        }
        if (tag == L"ul" || tag == L"ol") { if (!lists.empty()) lists.pop_back(); if (lists.empty()) blank(); return; }
        if (tag == L"li") { nl(); return; }
        if (tag == L"blockquote") {
            std::wstring t = Trim(pop());
            std::wstring q;
            size_t p = 0;
            for (;;) {
                size_t e = t.find(L'\n', p);
                std::wstring ln = t.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p);
                q += ln.empty() ? L">\n" : L"> " + ln + L"\n";
                if (e == std::wstring::npos) break;
                p = e + 1;
            }
            blank(); out() += q; blank();
            return;
        }
        if (tag == L"th" || tag == L"td") {
            if (cellDepth) cellDepth--;
            std::wstring c = Trim(pop());
            std::wstring o;
            for (wchar_t ch : c) { if (ch == L'\n') o += L' '; else if (ch == L'|') o += L"\\|"; else o += ch; }
            row.push_back(o); rowHasCells = true;
            return;
        }
        if (tag == L"tr") {
            if (!rowHasCells) return;
            nl();
            std::wstring line = L"|";
            for (const std::wstring& c : row) line += L" " + c + L" |";
            out() += line + L"\n";
            if (rowsDone == 0) {
                std::wstring sep = L"|";
                for (size_t k = 0; k < row.size(); k++) sep += L" --- |";
                out() += sep + L"\n";
            }
            rowsDone++;
            return;
        }
        if (tag == L"table") { blank(); return; }
    }

    void pre(const std::wstring& attrs, const std::wstring& inner) {
        std::wstring lang;
        auto langOf = [](const std::wstring& cls) {
            size_t p = cls.find(L"language-");
            if (p == std::wstring::npos) p = cls.find(L"lang-");
            if (p == std::wstring::npos) return std::wstring();
            p = cls.find(L'-', p) + 1;
            size_t e = p;
            while (e < cls.size() && !iswspace(cls[e])) e++;
            return cls.substr(p, e - p);
        };
        lang = langOf(GetAttr(attrs, L"class"));
        std::wstring code;
        std::wstring low = LowerAscii(inner);
        size_t c = low.find(L"<code");
        if (c != std::wstring::npos) {
            size_t gt = inner.find(L'>', c);
            size_t ce = low.rfind(L"</code");
            if (lang.empty()) lang = langOf(GetAttr(inner.substr(c + 5, gt == std::wstring::npos ? 0 : gt - c - 5), L"class"));
            if (gt != std::wstring::npos && ce != std::wstring::npos && ce > gt) code = inner.substr(gt + 1, ce - gt - 1);
            else code = inner;
        } else code = inner;
        // <br> ve blok etiketlerini satır sonuna çevir
        std::wstring tmp, lc = LowerAscii(code);
        for (size_t i = 0; i < code.size(); i++) {
            if (lc.compare(i, 3, L"<br") == 0) tmp += L'\n';
            tmp += code[i];
        }
        code = StripTags(tmp);
        while (!code.empty() && (code.back() == L'\n' || code.back() == L'\r')) code.pop_back();
        while (!code.empty() && code[0] == L'\n') code.erase(0, 1);
        std::wstring fixed;
        for (wchar_t ch : code) if (ch != L'\r') fixed += ch;
        blank();
        out() += L"```" + lang + L"\n" + fixed + L"\n```";
        blank();
    }

    std::wstring run(const std::wstring& html) {
        std::wstring low = LowerAscii(html);
        size_t i = 0, n = html.size();
        std::wstring textBuf;
        auto flushText = [&]() { if (!textBuf.empty()) { if (!skip) text(HtmlDecode(textBuf)); textBuf.clear(); } };
        while (i < n) {
            if (html[i] != L'<') { textBuf += html[i++]; continue; }
            if (low.compare(i, 4, L"<!--") == 0) {
                flushText();
                size_t e = low.find(L"-->", i + 4);
                i = e == std::wstring::npos ? n : e + 3;
                continue;
            }
            size_t j = i + 1;
            bool closing = j < n && html[j] == L'/';
            if (closing) j++;
            size_t ns = j;
            while (j < n && (iswalnum(html[j]) || html[j] == L'-' || html[j] == L':')) j++;
            if (j == ns) { textBuf += html[i++]; continue; }   // "<" düz metin
            std::wstring tag = low.substr(ns, j - ns);
            size_t gt = j;
            wchar_t q = 0;
            while (gt < n) {
                if (q) { if (html[gt] == q) q = 0; }
                else if (html[gt] == L'"' || html[gt] == L'\'') q = html[gt];
                else if (html[gt] == L'>') break;
                gt++;
            }
            std::wstring attrs = html.substr(j, gt - j);
            flushText();
            i = gt < n ? gt + 1 : n;
            if (!closing && !skip) {
                std::wstring cls = LowerAscii(GetAttr(attrs, L"class"));
                if (cls.find(L"katex-display") != std::wstring::npos) displayMath = true;
                // KaTeX'in görsel kopyası: atla (formül MathML içindeki TeX'ten alınır)
                if (tag == L"span" && cls.find(L"katex-html") != std::wstring::npos) {
                    int depth = 1;
                    size_t q = i;
                    while (depth > 0 && q < n) {
                        size_t o = low.find(L"<span", q), c = low.find(L"</span", q);
                        if (c == std::wstring::npos) { q = n; break; }
                        if (o != std::wstring::npos && o < c) { depth++; q = o + 5; }
                        else { depth--; q = c + 6; }
                    }
                    size_t g2 = html.find(L'>', q > 0 ? q - 1 : q);
                    i = g2 == std::wstring::npos ? n : g2 + 1;
                    continue;
                }
                if (tag == L"math") {
                    size_t e = low.find(L"</math", i);
                    std::wstring inner = html.substr(i, e == std::wstring::npos ? std::wstring::npos : e - i);
                    std::wstring li = LowerAscii(inner);
                    size_t ap = li.find(L"application/x-tex");
                    bool block = displayMath || LowerAscii(GetAttr(attrs, L"display")) == L"block";
                    std::wstring tex;
                    if (ap != std::wstring::npos) {
                        size_t gt2 = inner.find(L'>', ap);
                        size_t ae = gt2 == std::wstring::npos ? std::wstring::npos : li.find(L"</annotation", gt2);
                        if (ae != std::wstring::npos) tex = Trim(HtmlDecode(inner.substr(gt2 + 1, ae - gt2 - 1)));
                    }
                    if (tex.empty()) tex = Trim(StripTags(inner));
                    if (!tex.empty()) {
                        if (block) { blank(); out() += L"$$" + tex + L"$$"; blank(); }
                        else out() += L"$" + tex + L"$";
                    }
                    displayMath = false;
                    if (e == std::wstring::npos) i = n;
                    else { size_t g2 = html.find(L'>', e); i = g2 == std::wstring::npos ? n : g2 + 1; }
                    continue;
                }
            }
            if (!closing && tag == L"pre" && !skip) {
                size_t e = low.find(L"</pre", i);
                std::wstring inner = html.substr(i, e == std::wstring::npos ? std::wstring::npos : e - i);
                pre(attrs, inner);
                if (e == std::wstring::npos) i = n;
                else { size_t g2 = html.find(L'>', e); i = g2 == std::wstring::npos ? n : g2 + 1; }
                continue;
            }
            if (closing) closeTag(tag); else openTag(tag, attrs);
        }
        flushText();
        std::wstring all;
        for (const std::wstring& b : bufs) all += b;
        // Temizlik: satır sonu boşlukları, art arda boş satırlar
        std::vector<std::wstring> lines;
        size_t p = 0;
        for (;;) {
            size_t e = all.find(L'\n', p);
            std::wstring ln = all.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p);
            while (!ln.empty() && (ln.back() == L' ' || ln.back() == L'\t')) ln.pop_back();
            lines.push_back(ln);
            if (e == std::wstring::npos) break;
            p = e + 1;
        }
        static const wchar_t* langs[] = { L"python", L"javascript", L"typescript", L"java", L"c", L"c++", L"cpp", L"c#",
            L"csharp", L"go", L"rust", L"ruby", L"php", L"swift", L"kotlin", L"sql", L"json", L"yaml", L"xml", L"html", L"css",
            L"bash", L"shell", L"sh", L"powershell", L"dart", L"scala", L"r", L"matlab", L"markdown", L"text", L"plaintext",
            L"jsx", L"tsx", L"vb", L"lua", L"perl", L"dockerfile", L"ini", L"toml", L"graphql", L"diff", nullptr };
        for (size_t k = 0; k < lines.size(); k++) {
            if (lines[k] != L"```") continue;
            size_t j = k;
            while (j > 0 && Trim(lines[j - 1]).empty()) j--;
            if (j == 0) continue;
            std::wstring cand = LowerAscii(Trim(lines[j - 1]));
            for (int q = 0; langs[q]; q++) if (cand == langs[q]) {
                lines[k] = L"```" + (cand == L"c++" ? std::wstring(L"cpp") : cand == L"c#" ? std::wstring(L"csharp") : cand);
                lines.erase(lines.begin() + (j - 1));
                break;
            }
        }
        std::wstring res;
        bool prevBlank = true, inFence = false;
        for (std::wstring& ln : lines) {
            if (StartsWith(ln, L"```")) inFence = !inFence;
            if (!inFence && !StartsWith(ln, L"```")) {
                size_t k = 0;   // satır başındaki gereksiz boşluk (liste girintisi hariç)
                while (k < ln.size() && ln[k] == L' ') k++;
                bool listy = k < ln.size() && (ln[k] == L'-' || iswdigit(ln[k]));
                if (!listy) ln.erase(0, k);
            }
            bool isBlank = ln.empty();
            if (isBlank && prevBlank && !inFence) continue;
            res += ln + L"\r\n";
            prevBlank = isBlank;
        }
        while (StartsWith(res, L"\r\n")) res.erase(0, 2);
        while (res.size() >= 2 && res.compare(res.size() - 2, 2, L"\r\n") == 0) res.erase(res.size() - 2);
        return res;
    }
};

static std::wstring ClipboardHtmlFragment() {
    UINT cf = RegisterClipboardFormatW(L"HTML Format");
    if (!cf || !IsClipboardFormatAvailable(cf)) return std::wstring();
    std::wstring result;
    if (!OpenClipboard(g_hwnd)) return result;
    HANDLE h = GetClipboardData(cf);
    if (h) {
        const char* p = (const char*)GlobalLock(h);
        if (p) {
            size_t sz = GlobalSize(h);
            std::string s(p, strnlen(p, sz));
            GlobalUnlock(h);
            auto num = [&](const char* key) -> long {
                size_t k = s.find(key);
                return k == std::string::npos ? -1 : atol(s.c_str() + k + strlen(key));
            };
            long a = num("StartFragment:"), b = num("EndFragment:");
            std::string frag;
            if (a >= 0 && b > a && (size_t)b <= s.size()) frag = s.substr(a, b - a);
            else {
                size_t x = s.find("<!--StartFragment-->"), y = s.find("<!--EndFragment-->");
                if (x != std::string::npos && y != std::string::npos && y > x) frag = s.substr(x + 20, y - x - 20);
            }
            result = FromUtf8(frag.data(), frag.size());
        }
    }
    CloseClipboard();
    return result;
}

static std::wstring ClipboardPlain() {
    std::wstring r;
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(g_hwnd)) return r;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) { const wchar_t* p = (const wchar_t*)GlobalLock(h); if (p) { r = p; GlobalUnlock(h); } }
    CloseClipboard();
    return r;
}

// Panodaki düz metin zaten Markdown kaynağı mı? (Yapay zekâ uygulamalarının "Kopyala" düğmesi Markdown verir.)
// "1." ya da "-" ile başlayan satırlar ekrandan kopyalanan biçimli metinde de bulunduğu için zayıf işarettir.
static bool LooksLikeMarkdown(const std::wstring& t) {
    if (t.find(L"```") != std::wstring::npos || t.find(L"**") != std::wstring::npos || t.find(L"](http") != std::wstring::npos)
        return true;
    int strong = 0;
    size_t p = 0;
    while (p < t.size()) {
        size_t e = t.find(L'\n', p);
        std::wstring ln = Trim(t.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p));
        if (StartsWith(ln, L"# ") || StartsWith(ln, L"## ") || StartsWith(ln, L"### ") || StartsWith(ln, L"#### ") ||
            StartsWith(ln, L"- [ ] ") || StartsWith(ln, L"- [x] ") || (StartsWith(ln, L"|") && ln.find(L"---") != std::wstring::npos))
            strong++;
        if (e == std::wstring::npos) break;
        p = e + 1;
    }
    return strong > 0;
}

static bool HtmlHasStructure(const std::wstring& html) {
    std::wstring l = LowerAscii(html);
    const wchar_t* tags[] = { L"<h1", L"<h2", L"<h3", L"<h4", L"<li", L"<strong", L"<b>", L"<em", L"<i>",
                              L"<pre", L"<code", L"<table", L"<blockquote", L"<a ", L"<ul", L"<ol" };
    for (const wchar_t* t : tags) if (l.find(t) != std::wstring::npos) return true;
    return false;
}

static void PasteIntoBody(bool plainOnly) {
    if (const Note* cn = FindNote(g_curId)) if (cn->kind != NK_MD) plainOnly = true;   // yalnız Markdown notları dönüştürülür
    std::wstring plain = ClipboardPlain();
    std::wstring ins;
    if (!plainOnly && !LooksLikeMarkdown(plain)) {
        std::wstring html = ClipboardHtmlFragment();
        if (!html.empty() && HtmlHasStructure(html)) { HtmlToMd conv; ins = conv.run(html); }
    }
    if (Trim(ins).empty()) ins = plain;
    if (ins.empty()) return;
    ins = NormalizeNewlines(ins);
    SendMessageW(g_hBody, EM_REPLACESEL, TRUE, (LPARAM)ins.c_str());
    SendMessageW(g_hBody, EM_SCROLLCARET, 0, 0);
}

static LRESULT CALLBACK BodySubclassProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_PASTE) { PasteIntoBody(false); return 0; }
    return DefSubclassProc(h, m, w, l);
}

static void SetPreview(bool on) {
    if (on && !FindNote(g_curId)) on = false;
    g_preview = on;
    bool wv = UseWebView();
    if (on) { CommitCurrent(); PreviewRefresh(); }
    ShowWindow(g_hBody, on ? SW_HIDE : SW_SHOW);
    ShowWindow(g_hPrev, on && !wv ? SW_SHOW : SW_HIDE);
    Layout();
    if (on && wv) WvShow(true);
    if (!on) PreviewRefresh();   // kenar paneli düzenleme moduna geçsin
    SetWindowTextW(g_hBtnPrev, on ? T(L"Düzenle") : T(L"Önizleme"));
    if (on) { if (!wv) SetFocus(g_hPrev); } else SetFocus(g_hBody);
}

static void WrapSelection(const wchar_t* mk) {
    if (g_preview || GetFocus() != g_hBody) return;
    DWORD a = 0, b = 0;
    SendMessageW(g_hBody, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    std::wstring t = GetText(g_hBody);
    a = std::min<DWORD>(a, (DWORD)t.size()); b = std::min<DWORD>(b, (DWORD)t.size());
    if (b < a) std::swap(a, b);
    std::wstring sel = t.substr(a, b - a), m = mk;
    std::wstring rep = m + sel + m;
    SendMessageW(g_hBody, EM_REPLACESEL, TRUE, (LPARAM)rep.c_str());
    DWORD s = a + (DWORD)m.size();
    SendMessageW(g_hBody, EM_SETSEL, s, s + (DWORD)sel.size());
}

// ---------------------------------------------------------------------
//  Durum çubuğu, tepsi simgesi, hatırlatmalar
// ---------------------------------------------------------------------
static void UpdateStatus() {
    if (!g_hStatus) return;
    std::wstring s0 = g_saveError ? T(L"Kaydetme hatası!") : (g_dirty ? T(L"Kaydediliyor...") : T(L"Kaydedildi (şifreli)"));
    if (!g_saveError && (int)(g_flashUntil - GetTickCount()) > 0) s0 = g_flashMsg;
    std::wstring s1 = Fmt(T(L"%1 not"), std::to_wstring(g_notes.size()));
    if (const Note* cn = FindNote(g_curId)) s1 += L"  \x00b7  " + KindName(cn->kind);
    const Note* nx = nullptr;
    for (const Note& n : g_notes)
        if (n.hasDue && !n.notified && (!nx || n.due < nx->due)) nx = &n;
    std::wstring s2 = nx ? T(L"Sonraki hatırlatma: ") + FormatFT(nx->due) + L"  \x2013  " + DisplayTitle(*nx)
                         : T(L"Bekleyen hatırlatma yok");
    g_statusText[0] = s0; g_statusText[1] = s1; g_statusText[2] = s2;
    for (int i = 0; i < 3; i++) SendMessageW(g_hStatus, SB_SETTEXTW, i | SBT_OWNERDRAW | SBT_NOBORDERS, (LPARAM)i);
    InvalidateRect(g_hStatus, NULL, TRUE);
}

static void TrayAdd() {
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = g_hIconSm;
    lstrcpynW(g_nid.szTip, APP_NAME, ARRAYSIZE(g_nid.szTip));
    Shell_NotifyIconW(NIM_ADD, &g_nid);
    g_nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
}
static void TrayBalloon(const std::wstring& title, const std::wstring& text) {
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_INFO;
    lstrcpynW(n.szInfoTitle, title.c_str(), ARRAYSIZE(n.szInfoTitle));
    lstrcpynW(n.szInfo, text.c_str(), ARRAYSIZE(n.szInfo));
    n.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

static void ProcessPendingReminders() {
    if (g_inReminder || g_locked) return;
    g_inReminder = true;
    while (!g_pending.empty()) {
        int id = g_pending.front();
        g_pending.erase(g_pending.begin());
        Note* n = FindNote(id);
        if (!n) continue;
        std::wstring snippet = Trim(n->body);
        if (snippet.size() > 240) snippet = snippet.substr(0, 240) + L"...";
        std::wstring msg = Fmt(T(L"\"%1\" notunun vadesi geldi.\n\nVade: %2"), DisplayTitle(*n), FormatFT(n->due));
        if (!snippet.empty()) msg += L"\n\n" + snippet;
        msg += T(L"\n\n\x2022 Evet: Notu aç\n\x2022 Hayır: 10 dakika ertele\n\x2022 İptal: Kapat");
        HWND owner = IsWindowVisible(g_hwnd) ? g_hwnd : NULL;
        int r = MessageBoxW(owner, msg.c_str(), T(L"Hatırlatma - Cella Tabula"),
                            MB_YESNOCANCEL | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
        n = FindNote(id);
        if (!n) continue;
        if (r == IDYES) {
            if (!IsWindowVisible(g_hwnd)) ShowWindow(g_hwnd, SW_SHOW);
            if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
            SetForegroundWindow(g_hwnd);
            if (g_preview) SetPreview(false);
            OpenNote(id);
        } else if (r == IDNO) {
            n->due = RoundToMinute(NowFT()) + 10 * FT_MINUTE;
            n->hasDue = true;
            n->notified = false;
            if (id == g_curId) LoadEditorDue(n);
            UpdateListItem(*n);
            MarkDirty();
        }
    }
    g_inReminder = false;
    UpdateStatus();
}

static void CheckReminders() {
    uint64_t now = NowFT();
    int fired = 0;
    std::wstring firstTitle;
    for (Note& n : g_notes) {
        if (n.hasDue && !n.notified && n.due <= now) {
            n.notified = true;
            g_pending.push_back(n.id);
            if (!fired) firstTitle = DisplayTitle(n);
            fired++;
        }
    }
    if (!fired) return;
    InvalidateRect(g_hList, NULL, FALSE);
    SaveData();
    if (g_locked) {
        std::wstring t = fired == 1 ? std::wstring(T(L"Bir notunuzun vadesi geldi.")) : Fmt(T(L"%1 notunuzun vadesi geldi."), std::to_wstring(fired));
        TrayBalloon(T(L"Hatırlatma"), t + (g_ks.noPw ? T(L" Görmek için tıklayın.") : T(L" Görmek için tıklayıp kilidi açın.")));
        MessageBeep(MB_ICONINFORMATION);
    } else {
        TrayBalloon(T(L"Hatırlatma"), firstTitle + (fired > 1 ? L" (+" + std::to_wstring(fired - 1) + L")" : L""));
        ProcessPendingReminders();
    }
}

// ---------------------------------------------------------------------
//  Kilitleme / gösterme
// ---------------------------------------------------------------------
static void SavePlacement() {
    WINDOWPLACEMENT wp = {}; wp.length = sizeof(wp);
    if (!GetWindowPlacement(g_hwnd, &wp)) return;
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, L"Placement", 0, REG_BINARY, (const BYTE*)&wp, sizeof(wp));
        RegCloseKey(k);
    }
}
static bool LoadPlacement(WINDOWPLACEMENT& wp) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    DWORD sz = sizeof(wp), type = 0;
    LONG r = RegQueryValueExW(k, L"Placement", NULL, &type, (BYTE*)&wp, &sz);
    RegCloseKey(k);
    return r == ERROR_SUCCESS && type == REG_BINARY && sz == sizeof(wp) && wp.length == sizeof(wp);
}

static void LockApp() {
    if (g_locked) return;
    CommitCurrent();
    SaveData();
    SavePlacement();
    if (g_preview) SetPreview(false);
    CloseFindDialog();   // sonuç listesinde not metni var
    ShowWindow(g_hwnd, SW_HIDE);
    g_locked = true;
    if (!g_trayHintShown) {
        g_trayHintShown = true;
        TrayBalloon(APP_NAME, g_ks.noPw ? T(L"Uygulama tepside çalışmaya ve hatırlatmaya devam ediyor.")
                                        : T(L"Notlarınız kilitlendi. Uygulama tepside çalışmaya ve hatırlatmaya devam ediyor."));
    }
}

static void ProcessImports() {
    if (g_locked || g_pendingImports.empty()) return;
    std::vector<std::wstring> files;
    files.swap(g_pendingImports);
    for (const std::wstring& f : files) ImportFile(f);
    SaveData();
}

static void ShowMain() {
    if (g_locked) {
        if (g_unlockOpen) return;
        g_unlockOpen = true;
        bool ok = PromptUnlockInMemory(NULL);
        g_unlockOpen = false;
        if (!ok) return;
        g_locked = false;
    }
    if (!IsWindowVisible(g_hwnd)) ShowWindow(g_hwnd, SW_SHOW);
    if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
    SetForegroundWindow(g_hwnd);
    ProcessImports();
    ProcessPendingReminders();
}

static void ExitApp() {
    g_exiting = true;
    CommitCurrent();
    SaveData();
    SavePlacement();
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    WvShutdown();
    DestroyWindow(g_hwnd);
}

// ---------------------------------------------------------------------
//  Ayarlar: otomatik başlatma, .md ilişkilendirme, şifre değiştirme
// ---------------------------------------------------------------------
static bool IsAutoStart() {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    LONG r = RegQueryValueExW(k, RUN_VALUE, NULL, NULL, NULL, NULL);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}
static void SetAutoStart(bool on) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return;
    if (on) {
        std::wstring v = L"\"" + ExePath() + L"\" /tray";
        RegSetValueExW(k, RUN_VALUE, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(k, RUN_VALUE);
    }
    RegCloseKey(k);
}
static void RegSetStr(HKEY root, const std::wstring& sub, const wchar_t* name, const std::wstring& val) {
    HKEY k;
    if (RegCreateKeyExW(root, sub.c_str(), 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(), (DWORD)((val.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(k);
    }
}
static void RegisterMdAssociation() {
    std::wstring exe = ExePath();
    std::wstring base = std::wstring(L"Software\\Classes\\") + PROG_ID;
    RegSetStr(HKEY_CURRENT_USER, base, NULL, T(L"Markdown belgesi"));
    RegSetStr(HKEY_CURRENT_USER, base + L"\\DefaultIcon", NULL, L"\"" + exe + L"\",0");
    RegSetStr(HKEY_CURRENT_USER, base + L"\\shell\\open\\command", NULL, L"\"" + exe + L"\" \"%1\"");
    const wchar_t* exts[] = { L".md", L".markdown", L".txt", L".sql", L".json" };
    for (const wchar_t* e : exts)
        RegSetStr(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") + e + L"\\OpenWithProgids", PROG_ID, L"");
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    MessageBoxW(g_hwnd,
        T(L".md, .txt, .sql ve .json dosyaları bu uygulamayla ilişkilendirildi.\n\n"
        L"Bu türde bir dosyaya sağ tıklayıp \"Birlikte aç\" menüsünden Cella Tabula'yı seçebilirsiniz. "
        L"Varsayılan uygulama yapmak isterseniz orada \"Her zaman bu uygulamayı kullan\" seçeneğini işaretleyin.\n\n"
        L"Açılan dosya yeni bir not olarak eklenir ve önizlemede gösterilir."),
        APP_NAME, MB_ICONINFORMATION);
}
static void ChangePassword() {
    std::wstring old;
    if (!AskPassword(g_hwnd, T(L"Şifre değiştir"), T(L"Mevcut şifrenizi girin."), old)) return;
    HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
    bool ok = CheckPassword(old);
    SetCursor(c);
    WipeString(old);
    if (!ok) { MessageBoxW(g_hwnd, T(L"Mevcut şifre yanlış."), APP_NAME, MB_ICONERROR); return; }
    std::wstring pw;
    if (!AskNewPassword(g_hwnd, T(L"Şifre değiştir"), T(L"Yeni şifrenizi belirleyin."), pw)) return;
    CommitCurrent();
    KeyState k = g_ks;
    c = SetCursor(LoadCursor(NULL, IDC_WAIT));
    ok = SetPasswordWrap(k, pw);
    SetCursor(c);
    WipeString(pw);
    if (!ok) { MessageBoxW(g_hwnd, T(L"Anahtar üretilemedi."), APP_NAME, MB_ICONERROR); return; }
    KeyState prev = g_ks;
    g_ks = k;
    SecureZeroMemory(&k, sizeof(k));
    if (SaveData()) {
        // Eski şifreyle açılan yedeği yenisiyle değiştir
        CopyFileW(g_dataFile.c_str(), g_bakFile.c_str(), FALSE);
        MessageBoxW(g_hwnd, T(L"Şifreniz değiştirildi."), APP_NAME, MB_ICONINFORMATION);
    } else {
        g_ks = prev;
    }
    SecureZeroMemory(&prev, sizeof(prev));
}

static void RecoveryKeyMenu() {
    const wchar_t* q = g_ks.hasRec
        ? T(L"Yeni bir kurtarma anahtarı oluşturulacak. Eski anahtar artık geçersiz olur.\n\nDevam etmek için şifrenizi girin.")
        : T(L"Şifrenizi unutursanız notlarınızı açabilmeniz için bir kurtarma anahtarı oluşturulacak.\n\nDevam etmek için şifrenizi girin.");
    if (!g_ks.noPw) {
    std::wstring pw;
    if (!AskPassword(g_hwnd, T(L"Kurtarma anahtarı"), q, pw)) return;
    HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
    bool ok = CheckPassword(pw);
    SetCursor(c);
    WipeString(pw);
    if (!ok) { MessageBoxW(g_hwnd, T(L"Şifre yanlış."), APP_NAME, MB_ICONERROR); return; }
    } else if (g_ks.hasRec &&
               MessageBoxW(g_hwnd, T(L"Yeni bir kurtarma anahtarı oluşturulacak. Eski anahtar artık geçersiz olur.\n\nDevam edilsin mi?"),
                           T(L"Kurtarma anahtarı"), MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return;
    }
    CommitCurrent();
    CreateRecoveryKey(g_hwnd);
}

// ---------------------------------------------------------------------
//  Kurulum, şifresiz kullanım, sıfırdan başlama
// ---------------------------------------------------------------------

// Eski veri dosyalarını tarihli bir arşiv klasörüne taşır (silmez)
static std::wstring ArchiveData() {
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t name[64];
    swprintf(name, 64, L"%04d-%02d-%02d_%02d-%02d-%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::wstring dir = g_dataDir + L"\\Arsiv";
    CreateDirectoryW(dir.c_str(), NULL);
    dir += L"\\" + std::wstring(name);
    CreateDirectoryW(dir.c_str(), NULL);
    const wchar_t* files[] = { L"notlar.dat", L"notlar.bak", L"notlar.anahtar", L"notlar.bozuk.dat", L"notlar.dat.tmp" };
    for (const wchar_t* f : files) {
        std::wstring src = g_dataDir + L"\\" + f;
        if (FileExists(src)) MoveFileExW(src.c_str(), (dir + L"\\" + f).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
    }
    return dir;
}

// Yeni defter kurar (g_notes boş olmalı)
static bool FirstRunSetup(HWND owner) {
    int choice = MessageBoxW(owner,
        T(L"Notlarınız bir şifreyle korunsun mu?\n\n"
        L"Evet: Bir şifre belirlersiniz, uygulama her açılışta şifre sorar.\n\n"
        L"Hayır: Şifresiz kullanılır. Notlar yine şifreli saklanır ama anahtar Windows hesabınıza bağlıdır. "
        L"Bu bilgisayarda sizin oturumunuzu açan herkes notları görebilir."),
        T(L"Cella Tabula - Kurulum"), MB_YESNOCANCEL | MB_ICONQUESTION | MB_SETFOREGROUND);
    if (choice == IDCANCEL) return false;
    KeyState k{};
    k.iters = KDF_ITERS;
    bool ok = RandomBytes(k.dek, 32);
    if (ok && choice == IDYES) {
        std::wstring pw;
        if (!AskNewPassword(owner, T(L"Şifre belirleyin"),
                T(L"Notlarınızı korumak için bir şifre belirleyin.\n"
                L"Ardından şifrenizi unutursanız kullanabileceğiniz bir kurtarma anahtarı verilecek."), pw)) {
            SecureZeroMemory(&k, sizeof(k));
            return false;
        }
        HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
        ok = SetPasswordWrap(k, pw);
        SetCursor(c);
        WipeString(pw);
    } else if (ok) {
        ok = MakePasswordless(k);
    }
    if (!ok) {
        SecureZeroMemory(&k, sizeof(k));
        MessageBoxW(owner, T(L"Şifreleme anahtarı üretilemedi."), APP_NAME, MB_ICONERROR);
        return false;
    }
    g_ks = k;
    SecureZeroMemory(&k, sizeof(k));
    AddWelcomeNote();
    g_suspendSave = false;
    if (!SaveData()) return false;
    if (choice == IDYES) {
        CreateRecoveryKey(owner);
    } else if (MessageBoxW(owner,
                   T(L"Windows yeniden kurulursa ya da notlar başka bilgisayara taşınırsa şifresiz defter açılamaz.\n\n"
                   L"Bu durum için bir kurtarma anahtarı oluşturulsun mu? (Önerilir)"),
                   APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES) {
        CreateRecoveryKey(owner);
    }
    return true;
}

// "Şifremi unuttum" seçenekleri: 0 = vazgeç, 1 = kurtarma anahtarı, 2 = sıfırdan başla
static int ForgotChoice(HWND owner, bool hasRec) {
    if (hasRec) {
        int r = MessageBoxW(owner,
            T(L"Kurtarma anahtarınız var mı?\n\n"
            L"Evet: Kurtarma anahtarını girin. Notlarınız açılır ve yeni şifre belirlersiniz.\n\n"
            L"Hayır: Defteri sıfırlayıp yeniden başlayın. Eski notlar silinmez, arşiv klasörüne taşınır "
            L"ama şifre ya da anahtar olmadan açılamaz."),
            T(L"Şifremi unuttum"), MB_YESNOCANCEL | MB_ICONQUESTION);
        return r == IDYES ? 1 : r == IDNO ? 2 : 0;
    }
    int r = MessageBoxW(owner,
        T(L"Bu defter için kurtarma anahtarı oluşturulmamış, bu yüzden notlar şifre olmadan açılamaz.\n\n"
        L"Defteri sıfırlayıp yeniden başlamak ister misiniz? Eski notlar silinmez, arşiv klasörüne taşınır."),
        T(L"Şifremi unuttum"), MB_YESNO | MB_ICONQUESTION);
    return r == IDYES ? 2 : 0;
}
static bool ConfirmReset(HWND owner) {
    return MessageBoxW(owner,
        T(L"Defter sıfırlanacak ve boş bir defterle yeniden başlayacaksınız.\n\n"
        L"Mevcut not dosyaları silinmez, veri klasöründeki \"Arsiv\" klasörüne taşınır. "
        L"Şifrenizi ya da kurtarma anahtarınızı sonradan bulursanız oradan geri yükleyebilirsiniz.\n\n"
        L"Emin misiniz?"),
        T(L"Sıfırdan başla"), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}

static void QuitWithoutSave() {
    g_exiting = true;
    g_dirty = false;
    KillTimer(g_hwnd, TIMER_SAVE);
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    WvShutdown();
    DestroyWindow(g_hwnd);
}

// Uygulama açıkken (tepsiden) sıfırlama
static bool ResetInMemory(HWND owner) {
    if (!ConfirmReset(owner)) return false;
    g_suspendSave = true;
    KillTimer(g_hwnd, TIMER_SAVE);
    std::wstring dir = ArchiveData();
    g_curId = -1;
    g_notes.clear();
    g_pending.clear();
    g_dirty = false;
    SecureZeroMemory(&g_ks, sizeof(g_ks));
    std::wstring m = T(L"Eski dosyalar şu klasöre taşındı:\n") + dir;
    MessageBoxW(owner, m.c_str(), APP_NAME, MB_ICONINFORMATION);
    if (!FirstRunSetup(owner)) {
        MessageBoxW(owner, T(L"Kurulum tamamlanmadı. Uygulama kapanacak; bir sonraki açılışta kurulum yeniden başlar."),
                    APP_NAME, MB_ICONINFORMATION);
        QuitWithoutSave();
        return false;
    }
    LoadNote(g_notes.empty() ? -1 : g_notes.front().id);
    RebuildList();
    UpdateStatus();
    return true;
}

static bool PromptUnlockInMemory(HWND owner) {
    if (g_ks.noPw) return true;
    int attempts = 0;
    for (;;) {
        std::wstring pw;
        INT_PTR r0 = AskPasswordEx(owner, APP_NAME, T(L"Notlarınız kilitli. Devam etmek için şifrenizi girin."), true, pw);
        if (r0 == IDC_FORGOT) {
            int ch = ForgotChoice(owner, g_ks.hasRec);
            if (ch == 2) return ResetInMemory(owner);
            if (ch != 1) continue;
            if (!AskRecoveryCode(owner, pw)) continue;
            HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
            bool ok = CheckRecovery(pw);
            SetCursor(c);
            WipeString(pw);
            if (!ok) { MessageBoxW(owner, T(L"Kurtarma anahtarı yanlış."), APP_NAME, MB_ICONERROR); continue; }
            KeyState k = g_ks;
            if (!ResetPasswordWith(k, owner)) { SecureZeroMemory(&k, sizeof(k)); return false; }
            g_ks = k;
            SecureZeroMemory(&k, sizeof(k));
            SaveData();
            MessageBoxW(owner, T(L"Yeni şifreniz kaydedildi. Kurtarma anahtarınız geçerliliğini koruyor."), APP_NAME, MB_ICONINFORMATION);
            return true;
        }
        if (r0 != IDOK) return false;
        HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
        bool ok = CheckPassword(pw);
        SetCursor(old);
        WipeString(pw);
        if (ok) return true;
        attempts++;
        MessageBoxW(owner, T(L"Şifre yanlış."), APP_NAME, MB_ICONERROR);
        if (attempts >= 3) Sleep(1000 * std::min(attempts - 2, 5));
    }
}

static void TogglePasswordless() {
    CommitCurrent();
    if (!g_ks.noPw) {
        std::wstring pw;
        if (!AskPassword(g_hwnd, T(L"Şifresiz kullan"), T(L"Şifre korumasını kaldırmak için mevcut şifrenizi girin."), pw)) return;
        HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
        bool ok = CheckPassword(pw);
        SetCursor(c);
        WipeString(pw);
        if (!ok) { MessageBoxW(g_hwnd, T(L"Şifre yanlış."), APP_NAME, MB_ICONERROR); return; }
        if (MessageBoxW(g_hwnd,
                T(L"Şifre kaldırılınca uygulama açılışta şifre sormaz ve kendiliğinden kilitlenmez.\n\n"
                L"Notlar yine şifreli saklanır ama anahtar Windows hesabınıza bağlanır. "
                L"Bu bilgisayarda sizin oturumunuzu açan herkes notlarınızı görebilir.\n\nDevam edilsin mi?"),
                T(L"Şifresiz kullan"), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
        KeyState k = g_ks, prev = g_ks;
        if (!MakePasswordless(k)) {
            MessageBoxW(g_hwnd, T(L"Windows anahtarı oluşturulamadı."), APP_NAME, MB_ICONERROR);
            SecureZeroMemory(&k, sizeof(k)); SecureZeroMemory(&prev, sizeof(prev));
            return;
        }
        g_ks = k;
        if (SaveData()) {
            CopyFileW(g_dataFile.c_str(), g_bakFile.c_str(), FALSE);
            MessageBoxW(g_hwnd, T(L"Şifre koruması kaldırıldı. Uygulama artık şifre sormadan açılacak."), APP_NAME, MB_ICONINFORMATION);
        } else {
            g_ks = prev;
            DeleteKeyFile();
        }
        SecureZeroMemory(&k, sizeof(k)); SecureZeroMemory(&prev, sizeof(prev));
    } else {
        std::wstring pw;
        if (!AskNewPassword(g_hwnd, T(L"Şifre koy"), T(L"Notlarınızı korumak için bir şifre belirleyin."), pw)) return;
        KeyState k = g_ks, prev = g_ks;
        HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
        bool ok = SetPasswordWrap(k, pw);
        SetCursor(c);
        WipeString(pw);
        if (!ok) { MessageBoxW(g_hwnd, T(L"Anahtar üretilemedi."), APP_NAME, MB_ICONERROR); return; }
        k.noPw = false;
        g_ks = k;
        if (SaveData()) {
            CopyFileW(g_dataFile.c_str(), g_bakFile.c_str(), FALSE);
            DeleteKeyFile();
            MessageBoxW(g_hwnd, T(L"Şifre koruması açıldı. Uygulama açılışta şifre soracak."), APP_NAME, MB_ICONINFORMATION);
            if (!g_ks.hasRec &&
                MessageBoxW(g_hwnd, T(L"Şifrenizi unutursanız diye bir kurtarma anahtarı oluşturulsun mu?"), APP_NAME,
                            MB_YESNO | MB_ICONQUESTION) == IDYES)
                CreateRecoveryKey(g_hwnd);
        } else {
            g_ks = prev;
        }
        SecureZeroMemory(&k, sizeof(k)); SecureZeroMemory(&prev, sizeof(prev));
    }
}

// ---------------------------------------------------------------------
//  Pencere düzeni
// ---------------------------------------------------------------------
// Tek satırlık metin kutusunu çerçeve kutusunun içinde dikeyde ortalar
static void PlaceEditInBox(HWND h, const RECT& box, HFONT f) {
    HDC dc = GetDC(h);
    HGDIOBJ o = SelectObject(dc, f);
    TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
    SelectObject(dc, o);
    ReleaseDC(h, dc);
    int eh = tm.tmHeight + S(2), bh = box.bottom - box.top;
    MoveWindow(h, box.left + S(8), box.top + (bh - eh) / 2, std::max(0, (int)(box.right - box.left) - S(16)), eh, TRUE);
}
static RECT Inset1(RECT r) { InflateRect(&r, -1, -1); return r; }

static void Layout() {
    RECT rc; GetClientRect(g_hwnd, &rc);
    SendMessageW(g_hStatus, WM_SIZE, 0, 0);
    RECT sr; GetWindowRect(g_hStatus, &sr);
    int sh = sr.bottom - sr.top;
    int parts[3] = { S(200), S(380), -1 };   // ortadaki: not sayısı ve açık notun türü
    SendMessageW(g_hStatus, SB_SETPARTS, 3, (LPARAM)parts);

    int m = S(10), rowH = S(30), btnH = S(30), gap = S(8);
    int L = g_listW > 0 ? g_listW : S(290);
    L = std::max(S(180), std::min(L, std::max(S(180), (int)rc.right / 2)));
    int H = rc.bottom - sh;

    // Sol: arama, liste, düğmeler
    g_rcSearchBox = RECT{ m, m, m + L, m + rowH };
    PlaceEditInBox(g_hSearch, g_rcSearchBox, g_fontUI);
    int ly = g_rcSearchBox.bottom + gap;
    g_rcListBox = RECT{ m, ly, m + L, std::max(ly, H - m - btnH - gap) };
    RECT lr = Inset1(g_rcListBox);
    MoveWindow(g_hList, lr.left, lr.top, lr.right - lr.left, std::max(0, (int)(lr.bottom - lr.top)), TRUE);
    int bw = (L - gap) / 2;
    MoveWindow(g_hBtnNew, m, H - m - btnH, bw, btnH, TRUE);
    MoveWindow(g_hBtnDel, m + bw + gap, H - m - btnH, L - bw - gap, btnH, TRUE);

    // Sağ: başlık, hatırlatma satırı, metin
    int x = m + L + m + S(4);
    int W = std::max(S(200), (int)rc.right - x - m);
    int lw = S(64);
    MoveWindow(g_hLblTitle, x, m + (rowH - S(20)) / 2 + S(1), lw, S(20), TRUE);
    g_rcTitleBox = RECT{ x + lw, m, x + W, m + rowH + S(4) };
    PlaceEditInBox(g_hTitle, g_rcTitleBox, g_fontTitle);
    int y2 = g_rcTitleBox.bottom + gap;
    MoveWindow(g_hDueChk, x, y2 + (rowH - S(18)) / 2, S(18), S(18), TRUE);
    MoveWindow(g_hLblDue, x + S(22), y2 + (rowH - S(20)) / 2 + S(1), lw + S(24), S(20), TRUE);
    MoveWindow(g_hDue, x + lw + S(48), y2 + (rowH - S(26)) / 2, S(170), S(26), TRUE);
    // Marginalia düğmesi en sağda (panel de sağda açılır), Önizleme onun solunda
    MoveWindow(g_hBtnMarg, x + W - S(130), y2, S(130), rowH, TRUE);
    MoveWindow(g_hBtnPrev, x + W - S(130) - S(8) - S(110), y2, S(110), rowH, TRUE);
    int by = y2 + rowH + gap;
    int bh = std::max(0, H - by - m);

    // Marginalia paneli: düzenleme modunda sağda ayrı bir şerit, önizlemede sayfanın içinde
    bool side = SideVisible();
    int sideW = side ? std::min(S(340), W / 3) : 0;
    int editW = side && !g_preview ? W - sideW - gap : W;
    g_rcBodyBox = RECT{ x, by, x + std::max(0, editW), by + bh };
    g_rcSideBox = side && !g_preview ? RECT{ x + W - sideW, by, x + W, by + bh } : RECT{ 0, 0, 0, 0 };
    RECT er = Inset1(g_rcBodyBox);
    MoveWindow(g_hBody, er.left, er.top, std::max(0, (int)(er.right - er.left)), std::max(0, (int)(er.bottom - er.top)), TRUE);
    RECT tr; GetClientRect(g_hBody, &tr);
    tr.left += S(6); tr.top += S(6); tr.right -= S(2);
    SendMessageW(g_hBody, EM_SETRECTNP, 0, (LPARAM)&tr);
    RECT pr = Inset1(RECT{ x, by, x + W, by + bh });
    MoveWindow(g_hPrev, pr.left, pr.top, pr.right - pr.left, pr.bottom - pr.top, TRUE);
    RECT wr = g_preview ? pr : Inset1(g_rcSideBox);
    WvSetBounds(wr);
    WvShow(g_preview ? UseWebView() : side, false);
    ShowWindow(g_hBtnMarg, UseWebView() && FindNote(g_curId) ? SW_SHOW : SW_HIDE);
    SizeListColumns();
    InvalidateRect(g_hwnd, NULL, TRUE);
}

static void UpdateMarginButton() {
    if (!g_hBtnMarg) return;
    Note* n = FindNote(g_curId);
    size_t open = 0;
    if (n) for (const Margin& m : n->margins) if (!m.resolved) open++;
    std::wstring t = std::wstring(SideVisible() ? L"\x25B8 " : L"\x25C2 ") + L"Marginalia";
    if (open) t += L" (" + std::to_wstring(open) + L")";
    SetWindowTextW(g_hBtnMarg, t.c_str());
}

// Not listesi ile editör arasındaki boşluk sürüklenerek liste genişletilir
static bool InSplitter(POINT pt) {
    int m = S(10);
    RECT lr; GetWindowRect(g_hList, &lr);
    POINT a = { lr.right, lr.top };
    ScreenToClient(g_hwnd, &a);
    return pt.x >= a.x && pt.x <= a.x + m + S(6) && pt.y >= m;
}

static HMENU BuildMenu() {
    HMENU bar = CreateMenu();
    HMENU f = CreatePopupMenu();
    AppendMenuW(f, MF_STRING, IDM_NEW, T(L"&Yeni not\tCtrl+N"));
    AppendMenuW(f, MF_STRING, IDM_SAVE, T(L"&Kaydet\tCtrl+S"));
    AppendMenuW(f, MF_SEPARATOR, 0, NULL);
    AppendMenuW(f, MF_STRING, IDM_IMPORT, T(L"&İçe aktar (.md .txt .sql .json)...\tCtrl+O"));
    AppendMenuW(f, MF_STRING, IDM_EXPORT, T(L"Notu &dışa aktar (.md .txt .sql .json)...\tCtrl+E"));
    AppendMenuW(f, MF_STRING, IDM_EXPORTHTML, T(L"Notu &HTML olarak dışa aktar...\tCtrl+Shift+E"));
    AppendMenuW(f, MF_STRING, IDM_EXPORTPDF, T(L"Notu &PDF olarak dışa aktar...\tCtrl+Shift+D"));
    AppendMenuW(f, MF_STRING, IDM_EXPORTALL, T(L"&Tüm notları klasöre dışa aktar..."));
    AppendMenuW(f, MF_SEPARATOR, 0, NULL);
    AppendMenuW(f, MF_STRING, IDM_LOCK, T(L"Ki&litle\tCtrl+L"));
    AppendMenuW(f, MF_STRING, IDM_EXIT, T(L"Çı&kış\tCtrl+Q"));
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)f, T(L"&Dosya"));

    HMENU e = CreatePopupMenu();
    AppendMenuW(e, MF_STRING, IDM_FMTJSON, T(L"&JSON biçimlendir\tCtrl+Shift+J"));
    AppendMenuW(e, MF_STRING, IDM_FMTSQL, T(L"&SQL biçimlendir\tCtrl+Shift+Q"));
    AppendMenuW(e, MF_STRING, IDM_MADD, T(L"Kenar notu &ekle\tCtrl+Shift+M"));
    AppendMenuW(e, MF_SEPARATOR, 0, NULL);
    AppendMenuW(e, MF_STRING, IDM_BOLD, T(L"&Kalın\tCtrl+B"));
    AppendMenuW(e, MF_STRING, IDM_ITALIC, T(L"&İtalik\tCtrl+I"));
    AppendMenuW(e, MF_STRING, IDM_PASTE, T(L"&Yapıştır (biçimi Markdown'a çevir)\tCtrl+V"));
    AppendMenuW(e, MF_STRING, IDM_PASTEPLAIN, T(L"&Düz metin olarak yapıştır\tCtrl+Shift+V"));
    AppendMenuW(e, MF_STRING, IDM_SELALL, T(L"&Tümünü seç\tCtrl+A"));
    AppendMenuW(e, MF_STRING, IDM_COPYRICH, T(L"Biçimiyle k&opyala (Word, Outlook)\tCtrl+Shift+C"));
    AppendMenuW(e, MF_SEPARATOR, 0, NULL);
    AppendMenuW(e, MF_STRING, IDM_FINDDLG, T(L"&Bul...\tCtrl+F"));
    AppendMenuW(e, MF_STRING, IDM_FINDNEXT, T(L"So&nrakini bul\tF3"));
    AppendMenuW(e, MF_STRING, IDM_FINDPREV, T(L"Ö&ncekini bul\tShift+F3"));
    AppendMenuW(e, MF_STRING, IDM_FIND, T(L"&Notlarda ara\tCtrl+Shift+F"));
    AppendMenuW(e, MF_SEPARATOR, 0, NULL);
    HMENU km = CreatePopupMenu();
    for (int k = 0; k < NK_COUNT; k++) AppendMenuW(km, MF_STRING, IDM_KIND_BASE + k, KindName(k, true).c_str());
    AppendMenuW(e, MF_POPUP, (UINT_PTR)km, T(L"Not &türü"));
    AppendMenuW(e, MF_SEPARATOR, 0, NULL);
    AppendMenuW(e, MF_STRING, IDM_DELETE, T(L"Notu &sil..."));
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)e, T(L"Dü&zen"));

    HMENU v = CreatePopupMenu();
    AppendMenuW(v, MF_STRING, IDM_PREVIEW, T(L"Markdown &önizleme\tCtrl+P"));
    AppendMenuW(v, MF_STRING, IDM_MTOGGLE, L"&Marginalia\tF7");
    AppendMenuW(v, MF_SEPARATOR, 0, NULL);
    HMENU th = CreatePopupMenu();
    AppendMenuW(th, MF_STRING, IDM_THEME_BASE + TH_SYSTEM, T(L"&Sistem"));
    AppendMenuW(th, MF_STRING, IDM_THEME_BASE + TH_LIGHT, T(L"&Açık"));
    AppendMenuW(th, MF_STRING, IDM_THEME_BASE + TH_SEPIA, T(L"S&epya"));
    AppendMenuW(th, MF_STRING, IDM_THEME_BASE + TH_DARK, T(L"&Koyu"));
    AppendMenuW(v, MF_POPUP, (UINT_PTR)th, T(L"&Tema"));
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)v, T(L"&Görünüm"));

    HMENU s = CreatePopupMenu();
    AppendMenuW(s, MF_STRING, IDM_CHPASS, T(L"Şifreyi &değiştir..."));
    AppendMenuW(s, MF_STRING, IDM_RECOVERY, T(L"K&urtarma anahtarı oluştur..."));
    AppendMenuW(s, MF_STRING, IDM_NOPASS, T(L"Şifre&siz kullan"));
    AppendMenuW(s, MF_STRING, IDM_AUTOSTART, T(L"&Windows açılışında başlat"));
    AppendMenuW(s, MF_STRING, IDM_ASSOC, T(L"Dosya türlerini (.md .txt .sql .json) bu uygulamayla &ilişkilendir"));
    AppendMenuW(s, MF_SEPARATOR, 0, NULL);
    AppendMenuW(s, MF_STRING, IDM_OPENDIR, T(L"Veri &klasörünü aç"));
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)s, T(L"&Ayarlar"));

    HMENU h = CreatePopupMenu();
    AppendMenuW(h, MF_STRING, IDM_ABOUT, T(L"&Hakkında"));
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)h, T(L"&Yardım"));

    HMENU lg = CreatePopupMenu();
    for (int i = 0; i < LNG_COUNT; i++) AppendMenuW(lg, MF_STRING, IDM_LANG_BASE + i, LANG_NAMES[i]);
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)lg, L"Dil / &Language");
    return bar;
}

static LRESULT CALLBACK ListSubclassProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR);
static void CreateControls(HWND hwnd) {
    auto mk = [&](DWORD ex, const wchar_t* cls, const wchar_t* text, DWORD style, int id) {
        HWND h = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd,
                                 (HMENU)(INT_PTR)id, g_hInst, NULL);
        SendMessageW(h, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        return h;
    };
    g_hSearch = mk(0, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, IDC_SEARCH);
    SendMessageW(g_hSearch, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"Notlarda ara..."));

    g_hList = mk(0, WC_LISTVIEWW, L"",
                 LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP, IDC_LIST);
    ListView_SetExtendedListViewStyle(g_hList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    SetWindowTheme(g_hList, L"Explorer", NULL);
    SetWindowSubclass(g_hList, ListSubclassProc, 2, 0);
    LVCOLUMNW col = {};
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.pszText = (LPWSTR)T(L"Başlık"); col.cx = S(160);
    SendMessageW(g_hList, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
    col.pszText = (LPWSTR)T(L"Hatırlatma"); col.cx = S(118);
    SendMessageW(g_hList, LVM_INSERTCOLUMNW, 1, (LPARAM)&col);

    g_hBtnNew = mk(0, L"BUTTON", T(L"+ Yeni Not"), BS_OWNERDRAW | WS_TABSTOP, IDC_BTNNEW);
    g_hBtnDel = mk(0, L"BUTTON", T(L"Sil"), BS_OWNERDRAW | WS_TABSTOP, IDC_BTNDEL);
    g_hLblTitle = mk(0, L"STATIC", T(L"Başlık:"), SS_LEFT, IDC_LBLTITLE);
    SendMessageW(g_hLblTitle, WM_SETFONT, (WPARAM)g_fontHead, TRUE);
    g_hTitle = mk(0, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, IDC_TITLE);
    SendMessageW(g_hTitle, WM_SETFONT, (WPARAM)g_fontTitle, TRUE);
    SendMessageW(g_hTitle, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"Not başlığı"));
    g_hDueChk = mk(0, L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, IDC_DUECHK);
    g_hLblDue = mk(0, L"STATIC", T(L"Hatırlat:"), SS_LEFT | SS_NOTIFY, IDC_LBLDUE);
    SendMessageW(g_hLblDue, WM_SETFONT, (WPARAM)g_fontHead, TRUE);
    g_hDue = mk(0, DATETIMEPICK_CLASSW, L"", DTS_SHORTDATEFORMAT | WS_TABSTOP, IDC_DUE);
    SendMessageW(g_hDue, DTM_SETFORMATW, 0, (LPARAM)L"dd'.'MM'.'yyyy'   'HH':'mm");
    g_hBtnPrev = mk(0, L"BUTTON", T(L"Önizleme"), BS_OWNERDRAW | WS_TABSTOP, IDC_BTNPREV);
    g_hBtnMarg = mk(0, L"BUTTON", L"Marginalia", BS_OWNERDRAW | WS_TABSTOP, IDC_BTNMARG);

    g_hBody = mk(0, L"EDIT", L"",
                 ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | ES_NOHIDESEL | WS_VSCROLL | WS_TABSTOP, IDC_BODY);
    SendMessageW(g_hBody, WM_SETFONT, (WPARAM)g_fontBody, TRUE);
    SendMessageW(g_hBody, EM_SETLIMITTEXT, 0x7FFFFFFE, 0);
    SendMessageW(g_hBody, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(6), S(6)));
    int tabs = 16;
    SendMessageW(g_hBody, EM_SETTABSTOPS, 1, (LPARAM)&tabs);
    SetWindowSubclass(g_hBody, BodySubclassProc, 1, 0);

    g_hPrev = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                              WS_CHILD | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL,
                              0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)IDC_PREVIEW, g_hInst, NULL);
    SendMessageW(g_hPrev, EM_SETEVENTMASK, 0, ENM_LINK);
    SendMessageW(g_hPrev, EM_SETUNDOLIMIT, 0, 0);
    SendMessageW(g_hPrev, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(14), S(14)));

    g_hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE,
                                0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_STATUS, g_hInst, NULL);
    SendMessageW(g_hStatus, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
    SetWindowTheme(g_hStatus, L"", L"");   // klasik çizim: zemin rengi temadan gelir
}


static HMENU BuildMenu();
// Dil değişince menüyü ve kontrol metinlerini yeniler
static void ApplyLanguage(int lang) {
    if (lang < 0 || lang >= LNG_COUNT) return;
    g_lang = lang;
    SaveLang();
    CloseFindDialog();
    HMENU old = GetMenu(g_hwnd);
    g_hMenu = BuildMenu();
    SetMenu(g_hwnd, g_hMenu);
    if (old) DestroyMenu(old);
    SetWindowTextW(g_hwnd, APP_NAME);
    SetWindowTextW(g_hBtnNew, T(L"+ Yeni Not"));
    SetWindowTextW(g_hBtnDel, T(L"Sil"));
    SetWindowTextW(g_hLblTitle, T(L"Başlık:"));
    SetWindowTextW(g_hLblDue, T(L"Hatırlat:"));
    SetWindowTextW(g_hBtnPrev, g_preview ? T(L"Düzenle") : T(L"Önizleme"));
    SendMessageW(g_hSearch, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"Notlarda ara..."));
    SendMessageW(g_hTitle, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"Not başlığı"));
    LVCOLUMNW col = {};
    col.mask = LVCF_TEXT;
    col.pszText = (LPWSTR)T(L"Başlık");
    SendMessageW(g_hList, LVM_SETCOLUMNW, 0, (LPARAM)&col);
    col.pszText = (LPWSTR)T(L"Hatırlatma");
    SendMessageW(g_hList, LVM_SETCOLUMNW, 1, (LPARAM)&col);
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_TIP | NIF_SHOWTIP;
    lstrcpynW(n.szTip, APP_NAME, ARRAYSIZE(n.szTip));
    Shell_NotifyIconW(NIM_MODIFY, &n);
    RebuildList();
    UpdateStatus();
    PreviewRefresh();
    Layout();
}

// ---------------------------------------------------------------------
//  Tema uygulaması: kontroller, menü çubuğu, liste başlığı, durum çubuğu
// ---------------------------------------------------------------------

static void ApplyTheme() {
    InitPalette();
    ThemeTitleBar(g_hwnd);
    ListView_SetBkColor(g_hList, g_pal.list);
    ListView_SetTextBkColor(g_hList, g_pal.list);
    ListView_SetTextColor(g_hList, g_pal.ink);
    ThemeControl(g_hList, true);
    ThemeControl(ListView_GetHeader(g_hList), true);
    ThemeControl(g_hBody, false);
    ThemeControl(g_hSearch, false);
    ThemeControl(g_hTitle, false);
    ThemeFindDialog();
    ThemeControl(g_hDueChk, false);
    SendMessageW(g_hStatus, SB_SETBKCOLOR, 0, (LPARAM)g_pal.bg);
    SendMessageW(g_hPrev, EM_SETBKGNDCOLOR, 0, (LPARAM)g_pal.edit);
    if (g_wvCtl) {
        ICoreWebView2Controller2* c2 = nullptr;
        if (SUCCEEDED(g_wvCtl->QueryInterface(IID_WvController2, (void**)&c2)) && c2) {
            WvColor bg = { 255, GetRValue(g_pal.bg), GetGValue(g_pal.bg), GetBValue(g_pal.bg) };
            c2->put_DefaultBackgroundColor(bg);
            c2->Release();
        }
    }
    DrawMenuBar(g_hwnd);
    RedrawWindow(g_hwnd, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
    PreviewRefresh();
}

// Sahibi tarafından çizilen düğme (Yeni Not, Sil, Önizleme, Marginalia)
static void DrawOwnerButton(const DRAWITEMSTRUCT* d) {
    bool pressed = (d->itemState & ODS_SELECTED) != 0;
    bool disabled = (d->itemState & ODS_DISABLED) != 0;
    bool focus = (d->itemState & ODS_FOCUS) != 0 && !(d->itemState & ODS_NOFOCUSRECT);
    RECT r = d->rcItem;
    FillRect(d->hDC, &r, g_brBg);
    HBRUSH fill = pressed ? g_brHot : g_brPanel;
    HPEN pen = CreatePen(PS_SOLID, 1, focus ? g_pal.accent : g_pal.line);
    HGDIOBJ op = SelectObject(d->hDC, pen), ob = SelectObject(d->hDC, fill);
    RoundRect(d->hDC, r.left, r.top, r.right, r.bottom, S(8), S(8));
    SelectObject(d->hDC, op); SelectObject(d->hDC, ob);
    DeleteObject(pen);
    wchar_t text[128];
    GetWindowTextW(d->hwndItem, text, 128);
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, disabled ? g_pal.muted : g_pal.ink);
    HGDIOBJ of = SelectObject(d->hDC, g_fontUI);
    if (pressed) OffsetRect(&r, 0, 1);
    DrawTextW(d->hDC, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(d->hDC, of);
}

static void DrawStatusPart(const DRAWITEMSTRUCT* d) {
    FillRect(d->hDC, &d->rcItem, g_brBg);
    if (d->itemID >= 3) return;
    RECT r = d->rcItem;
    r.left += S(8);
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, d->itemID == 0 ? g_pal.ink : g_pal.muted);
    HGDIOBJ of = SelectObject(d->hDC, g_fontUI);
    DrawTextW(d->hDC, g_statusText[d->itemID].c_str(), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(d->hDC, of);
}

// Liste başlığı (sütun adları) temaya göre çizilir
static LRESULT CALLBACK ListSubclassProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_NOTIFY) {
        NMHDR* nh = (NMHDR*)l;
        HWND hdr = ListView_GetHeader(h);
        if (nh->hwndFrom == hdr && nh->code == NM_CUSTOMDRAW) {
            NMCUSTOMDRAW* cd = (NMCUSTOMDRAW*)l;
            if (cd->dwDrawStage == CDDS_PREPAINT) {
                RECT rc; GetClientRect(hdr, &rc);
                FillRect(cd->hdc, &rc, g_brPanel);
                RECT ln = rc; ln.top = ln.bottom - 1;
                FillRect(cd->hdc, &ln, g_brLine);
                return CDRF_NOTIFYITEMDRAW;
            }
            if (cd->dwDrawStage == CDDS_ITEMPREPAINT) {
                RECT r = cd->rc;
                FillRect(cd->hdc, &r, g_brPanel);
                RECT ln = r; ln.top = ln.bottom - 1; FillRect(cd->hdc, &ln, g_brLine);
                if (r.right - r.left > 2) { RECT sep = r; sep.left = sep.right - 1; sep.top += S(5); sep.bottom -= S(5); FillRect(cd->hdc, &sep, g_brLine); }
                wchar_t txt[128] = L"";
                HDITEMW hi = {};
                hi.mask = HDI_TEXT; hi.pszText = txt; hi.cchTextMax = 128;
                Header_GetItem(hdr, (int)cd->dwItemSpec, &hi);
                SetBkMode(cd->hdc, TRANSPARENT);
                SetTextColor(cd->hdc, g_pal.muted);
                HGDIOBJ of = SelectObject(cd->hdc, g_fontHead);
                r.left += S(7);
                DrawTextW(cd->hdc, txt, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                SelectObject(cd->hdc, of);
                return CDRF_SKIPDEFAULT;
            }
        }
    }
    return DefSubclassProc(h, m, w, l);
}

// Menü çubuğu: Windows'un belgelenmemiş UAH mesajlarıyla temaya göre çizilir
#define WM_UAHDRAWMENU      0x0091
#define WM_UAHDRAWMENUITEM  0x0092
typedef union { struct { DWORD cx, cy; } rgsizeBar[2]; struct { DWORD cx, cy; } rgsizePopup[4]; } UAHMENUITEMMETRICS;
typedef struct { DWORD rgcx[4]; DWORD fUpdateMaxWidths : 2; } UAHMENUPOPUPMETRICS;
typedef struct { HMENU hmenu; HDC hdc; DWORD dwFlags; } UAHMENU;
typedef struct { int iPosition; UAHMENUITEMMETRICS umim; UAHMENUPOPUPMETRICS umpm; } UAHMENUITEM;
typedef struct { DRAWITEMSTRUCT dis; UAHMENU um; UAHMENUITEM umi; } UAHDRAWMENUITEM;

static bool HandleMenuBarPaint(HWND hwnd, UINT msg, LPARAM lParam) {
    if (msg == WM_UAHDRAWMENU) {
        UAHMENU* um = (UAHMENU*)lParam;
        MENUBARINFO mbi = { sizeof(mbi) };
        if (!GetMenuBarInfo(hwnd, OBJID_MENU, 0, &mbi)) return false;
        RECT rw; GetWindowRect(hwnd, &rw);
        RECT rc = mbi.rcBar;
        OffsetRect(&rc, -rw.left, -rw.top);
        FillRect(um->hdc, &rc, g_brBg);
        return true;
    }
    if (msg == WM_UAHDRAWMENUITEM) {
        UAHDRAWMENUITEM* p = (UAHDRAWMENUITEM*)lParam;
        wchar_t text[256] = L"";
        MENUITEMINFOW mii = { sizeof(mii) };
        mii.fMask = MIIM_STRING; mii.dwTypeData = text; mii.cch = 255;
        GetMenuItemInfoW(p->um.hmenu, p->umi.iPosition, TRUE, &mii);
        UINT st = p->dis.itemState;
        bool hot = (st & (ODS_HOTLIGHT | ODS_SELECTED)) != 0;
        FillRect(p->um.hdc, &p->dis.rcItem, hot ? g_brHot : g_brBg);
        SetBkMode(p->um.hdc, TRANSPARENT);
        SetTextColor(p->um.hdc, (st & (ODS_INACTIVE | ODS_DISABLED | ODS_GRAYED)) ? g_pal.muted : g_pal.ink);
        DWORD fl = DT_CENTER | DT_SINGLELINE | DT_VCENTER;
        if (st & ODS_NOACCEL) fl |= DT_HIDEPREFIX;
        DrawTextW(p->um.hdc, text, -1, &p->dis.rcItem, fl);
        return true;
    }
    return false;
}
// Menü çubuğunun altında Windows'un çizdiği açık renkli çizgiyi örter
static void PaintMenuLine(HWND hwnd) {
    MENUBARINFO mbi = { sizeof(mbi) };
    if (!GetMenuBarInfo(hwnd, OBJID_MENU, 0, &mbi)) return;
    RECT rc; GetClientRect(hwnd, &rc);
    MapWindowPoints(hwnd, NULL, (POINT*)&rc, 2);
    RECT rw; GetWindowRect(hwnd, &rw);
    OffsetRect(&rc, -rw.left, -rw.top);
    RECT line = rc; line.bottom = line.top; line.top--;
    HDC dc = GetWindowDC(hwnd);
    FillRect(dc, &line, g_brBg);
    ReleaseDC(hwnd, dc);
}

// Kutuların ince çerçeveleri ve iç zemini
static void PaintBoxes(HDC dc) {
    RECT* boxes[] = { &g_rcSearchBox, &g_rcTitleBox, &g_rcListBox, &g_rcBodyBox, &g_rcSideBox };
    for (RECT* b : boxes) {
        if (IsRectEmpty(b)) continue;
        FillRect(dc, b, b == &g_rcListBox ? g_brList : b == &g_rcSideBox ? g_brBg : g_brEdit);
        FrameRect(dc, b, g_brLine);
    }
}

// Hakkında penceresi
static HFONT g_abFontName, g_abFontMb;
static INT_PTR CALLBACK AboutDlgProc(HWND d, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_CTLCOLORSTATIC) {
        int id = GetDlgCtrlID((HWND)l);
        HDC dc = (HDC)w;
        SetBkColor(dc, g_pal.bg);
        SetTextColor(dc, id == IDC_AB_TAG || id == IDC_AB_MB2 ? g_pal.muted : id == IDC_AB_MB ? g_pal.accent : g_pal.ink);
        return (INT_PTR)g_brBg;
    }
    if (INT_PTR r = DlgColor(msg, w)) return r;
    switch (msg) {
    case WM_INITDIALOG: {
        SetWindowTextW(d, T(L"Hakkında"));
        HICON app = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, S(48), S(48), 0);
        HICON mb = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_MOONBRASS), IMAGE_ICON, S(40), S(40), 0);
        SendDlgItemMessageW(d, IDC_AB_ICON, STM_SETICON, (WPARAM)app, 0);
        SendDlgItemMessageW(d, IDC_AB_MBICON, STM_SETICON, (WPARAM)mb, 0);
        g_abFontName = CreateFontW(-MulDiv(20, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Georgia");
        g_abFontMb = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        SendDlgItemMessageW(d, IDC_AB_NAME, WM_SETFONT, (WPARAM)g_abFontName, TRUE);
        SendDlgItemMessageW(d, IDC_AB_MB, WM_SETFONT, (WPARAM)g_abFontMb, TRUE);
        SetDlgItemTextW(d, IDC_AB_NAME, L"Cella Tabula");
        std::wstring tag = std::wstring(T(L"Notlarınız için korunan bir tablet")) + L"   \x00B7   " + APP_VERSION_ROMAN;
        SetDlgItemTextW(d, IDC_AB_TAG, tag.c_str());
        std::wstring m = std::wstring(T(L"Notlar AES-256-GCM ile şifrelenir; anahtar şifrenizden PBKDF2-SHA256 (")) +
            std::to_wstring(g_ks.iters) + T(L" tur) ile türetilir.\nŞifre koruması: ") + (g_ks.noPw ? T(L"kapalı") : T(L"açık")) +
            T(L"\nKurtarma anahtarı: ") + (g_ks.hasRec ? T(L"var") : T(L"yok")) +
            T(L"\n\nVeri dosyası:\n") + g_dataFile;
        SetDlgItemTextW(d, IDC_AB_TEXT, m.c_str());
        SetDlgItemTextW(d, IDC_AB_MB, L"MoonBrass Games");
        std::wstring yr = L"\x00A9 " + std::to_wstring(FTToLocalST(NowFT()).wYear) + L" MoonBrass Games";
        SetDlgItemTextW(d, IDC_AB_MB2, yr.c_str());
        SetDlgItemTextW(d, IDOK, T(L"Tamam"));
        ThemeDialog(d);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL) { EndDialog(d, IDOK); return TRUE; }
        break;
    case WM_DESTROY:
        if (g_abFontName) { DeleteObject(g_abFontName); g_abFontName = NULL; }
        if (g_abFontMb) { DeleteObject(g_abFontMb); g_abFontMb = NULL; }
        break;
    }
    return FALSE;
}

// ---------------------------------------------------------------------
//  Pencere prosedürü
// ---------------------------------------------------------------------
// ---------------------------------------------------------------------
//  Bul (Ctrl+F): notun içinde sonraki / önceki (F3 / Shift+F3) ve
//  "Tümünü bul": eşleşen satırları listeler, çift tıklayınca o yere gider.
// ---------------------------------------------------------------------
struct FindHit { int id; int pos; int len; };
static std::vector<FindHit> g_findHits;
static std::wstring g_findText;
static bool g_findCase = false, g_findAllNotes = true;

// Eşleşmeyi arar; bulunca konumu döndürür ve uzunluğu len'e yazar. Yoksa -1.
static int FindInText(const std::wstring& hay, const std::wstring& nd, size_t from, bool back, bool cs, int* len) {
    if (nd.empty() || hay.empty()) return -1;
    from = std::min(from, hay.size());
    if (cs) {
        size_t p;
        if (back) p = from >= nd.size() ? hay.rfind(nd, from - nd.size()) : std::wstring::npos;
        else p = hay.find(nd, from);
        if (p == std::wstring::npos) return -1;
        *len = (int)nd.size();
        return (int)p;
    }
    int found = 0, r;
    if (back) {
        if (!from) return -1;
        r = FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMEND | LINGUISTIC_IGNORECASE,
                            hay.c_str(), (int)from, nd.c_str(), (int)nd.size(), &found, NULL, NULL, 0);
        if (r < 0) return -1;
    } else {
        if (from >= hay.size()) return -1;
        r = FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | LINGUISTIC_IGNORECASE,
                            hay.c_str() + from, (int)(hay.size() - from), nd.c_str(), (int)nd.size(), &found, NULL, NULL, 0);
        if (r < 0) return -1;
        r += (int)from;
    }
    *len = found > 0 ? found : (int)nd.size();
    return r;
}

static void FindStatus(const std::wstring& t) {
    if (g_hFind) SetDlgItemTextW(g_hFind, IDC_FSTAT, t.c_str());
}

static void FindReadOptions() {
    if (!g_hFind) return;
    g_findText = GetText(GetDlgItem(g_hFind, IDC_FTEXT));
    g_findCase = IsDlgButtonChecked(g_hFind, IDC_FCASE) == BST_CHECKED;
    g_findAllNotes = IsDlgButtonChecked(g_hFind, IDC_FSCOPE) == BST_CHECKED;
}

// Düzenleyicide bir yeri seçip görünür yapar (önizlemedeyse düzenlemeye geçer)
static void FindSelect(int pos, int len) {
    if (g_preview) SetPreview(false);
    SendMessageW(g_hBody, EM_SETSEL, pos, pos + len);
    SendMessageW(g_hBody, EM_SCROLLCARET, 0, 0);
}

static void FindStep(bool back) {
    if (g_hFind) FindReadOptions();
    if (g_findText.empty()) { ShowFindDialog(); return; }
    if (g_locked || !FindNote(g_curId)) return;
    std::wstring t = GetText(g_hBody);
    DWORD a = 0, b = 0;
    SendMessageW(g_hBody, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    int len = 0;
    int p = FindInText(t, g_findText, back ? a : b, back, g_findCase, &len);
    bool wrapped = false;
    if (p < 0) {
        p = FindInText(t, g_findText, back ? t.size() : 0, back, g_findCase, &len);
        wrapped = p >= 0;
    }
    if (p < 0) {
        FindStatus(T(L"Bu notta bulunamadı."));
        if (!g_hFind) MessageBeep(MB_ICONINFORMATION);
        return;
    }
    FindSelect(p, len);
    FindStatus(wrapped ? (back ? T(L"Sona dönüldü.") : T(L"Başa dönüldü.")) : L"");
}

static void FindAll() {
    FindReadOptions();
    HWND lv = GetDlgItem(g_hFind, IDC_FRES);
    SendMessageW(lv, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(lv);
    g_findHits.clear();
    if (g_findText.empty() || g_locked) { SendMessageW(lv, WM_SETREDRAW, TRUE, 0); FindStatus(L""); return; }
    CommitCurrent();
    const size_t kMaxHits = 5000;
    int notes = 0;
    bool more = false;
    for (const Note& n : g_notes) {
        if (!g_findAllNotes && n.id != g_curId) continue;
        std::wstring t = n.id == g_curId ? GetText(g_hBody) : NormalizeNewlines(n.body);
        std::wstring title = DisplayTitle(n);
        size_t from = 0;
        bool any = false;
        int len = 0, p;
        while ((p = FindInText(t, g_findText, from, false, g_findCase, &len)) >= 0) {
            if (g_findHits.size() >= kMaxHits) { more = true; break; }
            size_t ls = t.rfind(L'\n', p);
            ls = ls == std::wstring::npos ? 0 : ls + 1;
            size_t le = t.find(L'\n', p);
            if (le == std::wstring::npos) le = t.size();
            std::wstring line = t.substr(ls, le - ls);
            while (!line.empty() && (line.back() == L'\r')) line.pop_back();
            for (wchar_t& c : line) if (c == L'\t') c = L' ';
            if (line.size() > 300) line = line.substr(0, 300) + L"\x2026";
            int lineNo = 1 + (int)std::count(t.begin(), t.begin() + ls, L'\n');
            g_findHits.push_back(FindHit{ n.id, p, len });
            int idx = (int)g_findHits.size() - 1;
            std::wstring ln = std::to_wstring(lineNo);
            LVITEMW it = {};
            it.mask = LVIF_TEXT | LVIF_PARAM; it.iItem = idx; it.pszText = (LPWSTR)title.c_str(); it.lParam = idx;
            SendMessageW(lv, LVM_INSERTITEMW, 0, (LPARAM)&it);
            LVITEMW st = {};
            st.iSubItem = 1; st.pszText = (LPWSTR)ln.c_str();
            SendMessageW(lv, LVM_SETITEMTEXTW, idx, (LPARAM)&st);
            st.iSubItem = 2; st.pszText = (LPWSTR)line.c_str();
            SendMessageW(lv, LVM_SETITEMTEXTW, idx, (LPARAM)&st);
            any = true;
            from = p + std::max(1, len);
        }
        if (any) notes++;
        if (more) break;
    }
    SendMessageW(lv, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lv, NULL, TRUE);
    if (g_findHits.empty()) FindStatus(T(L"Bulunamadı."));
    else {
        std::wstring m = Fmt(T(L"%1 sonuç, %2 notta."), std::to_wstring(g_findHits.size()), std::to_wstring(notes));
        if (more) m += L" " + std::wstring(T(L"(ilk 5000 sonuç gösteriliyor)"));
        FindStatus(m);
    }
}

static void FindGoToHit(int idx) {
    if (idx < 0 || idx >= (int)g_findHits.size()) return;
    const FindHit& h = g_findHits[idx];
    if (!FindNote(h.id)) { FindStatus(T(L"Bu not artık yok.")); return; }
    OpenNote(h.id);
    int n = GetWindowTextLengthW(g_hBody);
    if (h.pos + h.len > n) return;   // not o aradan beri değişti
    FindSelect(h.pos, h.len);
}

static void ThemeFindDialog() {
    if (!g_hFind) return;
    ThemeDialog(g_hFind);
    // Temalı onay kutuları koyu zeminde yazı rengini dinlemiyor; koyu temada klasik çizim
    for (int id : { IDC_FCASE, IDC_FSCOPE })
        if (g_pal.dark) SetWindowTheme(GetDlgItem(g_hFind, id), L"", L"");
    HWND lv = GetDlgItem(g_hFind, IDC_FRES);
    ListView_SetBkColor(lv, g_pal.list);
    ListView_SetTextBkColor(lv, g_pal.list);
    ListView_SetTextColor(lv, g_pal.ink);
    ThemeControl(lv, true);
    ThemeControl(ListView_GetHeader(lv), true);
    InvalidateRect(g_hFind, NULL, TRUE);
}

static INT_PTR CALLBACK FindDlgProc(HWND d, UINT msg, WPARAM w, LPARAM l) {
    if (INT_PTR r = DlgColor(msg, w)) return r;
    switch (msg) {
    case WM_INITDIALOG: {
        SetWindowTextW(d, T(L"Bul"));
        SetDlgItemTextW(d, IDC_FLABEL, T(L"Aranan:"));
        SetDlgItemTextW(d, IDC_FCASE, T(L"Büyük/küçük harf duyarlı"));
        SetDlgItemTextW(d, IDC_FSCOPE, T(L"Tümünü bul: tüm notlarda ara"));
        SetDlgItemTextW(d, IDC_FNEXT, T(L"Sonrakini bul"));
        SetDlgItemTextW(d, IDC_FPREV, T(L"Öncekini bul"));
        SetDlgItemTextW(d, IDC_FALL, T(L"Tümünü bul"));
        SetDlgItemTextW(d, IDCANCEL, T(L"Kapat"));
        CheckDlgButton(d, IDC_FCASE, g_findCase ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(d, IDC_FSCOPE, g_findAllNotes ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemTextW(d, IDC_FTEXT, g_findText.c_str());
        SendMessageW(d, WM_SETICON, ICON_SMALL, (LPARAM)g_hIconSm);
        HWND lv = GetDlgItem(d, IDC_FRES);
        ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        RECT rc; GetClientRect(lv, &rc);
        int W = rc.right - rc.left;
        LVCOLUMNW c = {};
        c.mask = LVCF_TEXT | LVCF_WIDTH;
        c.pszText = (LPWSTR)T(L"Not"); c.cx = W * 30 / 100;
        SendMessageW(lv, LVM_INSERTCOLUMNW, 0, (LPARAM)&c);
        c.pszText = (LPWSTR)T(L"Satır"); c.cx = W * 10 / 100;
        SendMessageW(lv, LVM_INSERTCOLUMNW, 1, (LPARAM)&c);
        c.pszText = (LPWSTR)T(L"Metin"); c.cx = W - W * 30 / 100 - W * 10 / 100 - GetSystemMetrics(SM_CXVSCROLL);
        SendMessageW(lv, LVM_INSERTCOLUMNW, 2, (LPARAM)&c);
        // Ana pencerenin sağ üstüne yerleş
        RECT mr, dr; GetWindowRect(g_hwnd, &mr); GetWindowRect(d, &dr);
        int x = mr.right - (dr.right - dr.left) - S(28), y = mr.top + S(90);
        SetWindowPos(d, NULL, std::max((int)mr.left, x), y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDC_FNEXT: case IDOK: {
            // Sonuç listesindeyken Enter seçili sonuca gider
            HWND lv = GetDlgItem(d, IDC_FRES);
            if (GetFocus() == lv) {
                int i = ListView_GetNextItem(lv, -1, LVNI_SELECTED);
                if (i >= 0) {
                    LVITEMW it = {}; it.mask = LVIF_PARAM; it.iItem = i;
                    SendMessageW(lv, LVM_GETITEMW, 0, (LPARAM)&it);
                    FindGoToHit((int)it.lParam);
                }
                return TRUE;
            }
            FindStep(false);
            return TRUE;
        }
        case IDC_FPREV: FindStep(true); return TRUE;
        case IDC_FALL:  FindAll(); return TRUE;
        case IDCANCEL:  CloseFindDialog(); return TRUE;
        }
        break;
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)l;
        if (nh->idFrom == IDC_FRES && nh->code == NM_DBLCLK) {
            int i = ListView_GetNextItem(nh->hwndFrom, -1, LVNI_SELECTED);
            if (i >= 0) {
                LVITEMW it = {}; it.mask = LVIF_PARAM; it.iItem = i;
                SendMessageW(nh->hwndFrom, LVM_GETITEMW, 0, (LPARAM)&it);
                FindGoToHit((int)it.lParam);
            }
            return TRUE;
        }
        break;
    }
    case WM_CLOSE:
        CloseFindDialog();
        return TRUE;
    }
    return FALSE;
}

static void ShowFindDialog() {
    if (g_locked) return;
    // Düzenleyicide tek satırlık bir seçim varsa aranan metin o olsun
    if (!g_preview && FindNote(g_curId)) {
        DWORD a = 0, b = 0;
        SendMessageW(g_hBody, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
        if (b > a && b - a <= 200) {
            std::wstring t = GetText(g_hBody);
            if (b <= t.size()) {
                std::wstring sel = t.substr(a, b - a);
                if (sel.find_first_of(L"\r\n") == std::wstring::npos) g_findText = sel;
            }
        }
    }
    if (!g_hFind) {
        g_hFind = CreateDialogParamW(g_hInst, MAKEINTRESOURCEW(IDD_FIND), g_hwnd, FindDlgProc, 0);
        if (!g_hFind) return;
        ThemeFindDialog();
        ShowWindow(g_hFind, SW_SHOW);
    } else {
        SetDlgItemTextW(g_hFind, IDC_FTEXT, g_findText.c_str());
        SetActiveWindow(g_hFind);
    }
    HWND e = GetDlgItem(g_hFind, IDC_FTEXT);
    SetFocus(e);
    SendMessageW(e, EM_SETSEL, 0, -1);
}

static int g_kindMenuW = 0;
static void MeasureKindItem(MEASUREITEMSTRUCT* mi) {
    mi->itemHeight = S(30);
    mi->itemWidth = std::max(S(140), g_kindMenuW - GetSystemMetrics(SM_CXMENUCHECK));
}
static void DrawKindItem(const DRAWITEMSTRUCT* d) {
    int k = (int)d->itemData;
    bool sel = (d->itemState & ODS_SELECTED) != 0;
    RECT rc = d->rcItem;
    FillRect(d->hDC, &rc, g_brPanel);
    if (sel) {
        RECT h = rc; InflateRect(&h, -S(3), -S(2));
        HBRUSH hb = CreateSolidBrush(g_pal.hot);
        HPEN pn = CreatePen(PS_SOLID, 1, g_pal.line);
        HGDIOBJ ob = SelectObject(d->hDC, hb), op = SelectObject(d->hDC, pn);
        RoundRect(d->hDC, h.left, h.top, h.right, h.bottom, S(8), S(8));
        SelectObject(d->hDC, ob); SelectObject(d->hDC, op);
        DeleteObject(hb); DeleteObject(pn);
        RECT bar = { h.left + S(5), h.top + S(6), h.left + S(8), h.bottom - S(6) };   // seçili satırda altın şerit
        HBRUSH ab = CreateSolidBrush(g_pal.accent); FillRect(d->hDC, &bar, ab); DeleteObject(ab);
    }
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, g_pal.ink);
    HGDIOBJ of = SelectObject(d->hDC, g_fontUI);
    std::wstring t = KindName(k);
    RECT tr = rc; tr.left += S(18);
    DrawTextW(d->hDC, t.c_str(), -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    if (k == NK_MD) {   // varsayılan
        SetTextColor(d->hDC, g_pal.muted);
        RECT vr = rc; vr.right -= S(12);
        DrawTextW(d->hDC, L"Enter", -1, &vr, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
    }
    SelectObject(d->hDC, of);
}

// Yeni not: türünü sor (Markdown varsayılan, Enter ile seçilir)
static int AskNewNoteKind() {
    // Uygulamanın renkleriyle kendimiz çiziyoruz (WM_MEASUREITEM / WM_DRAWITEM, ODT_MENU)
    HMENU m = CreatePopupMenu();
    for (int k = 0; k < NK_COUNT; k++) AppendMenuW(m, MF_OWNERDRAW, 1 + k, (LPCWSTR)(INT_PTR)k);
    MENUINFO mi = { sizeof(mi) };
    mi.fMask = MIM_BACKGROUND; mi.hbrBack = g_brPanel;
    SetMenuInfo(m, &mi);
    // Düğmenin üstünde, onunla aynı genişlikte açılır; düğmeyi ve durum çubuğunu örtmez
    RECT r; GetWindowRect(g_hBtnNew, &r);
    g_kindMenuW = r.right - r.left;
    PostMessageW(g_hwnd, WM_KEYDOWN, VK_DOWN, 0);   // ilk seçenek (Markdown) seçili gelsin
    int c = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_VERNEGANIMATION,
                                r.left, r.top - S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    return c >= 1 && c <= NK_COUNT ? c - 1 : -1;
}

// Açık notun türünü değiştir (metin aynen kalır, yalnız gösterim ve dışa aktarma değişir)
static void SetNoteKind(int k) {
    Note* n = FindNote(g_curId);
    if (!n || k < 0 || k >= NK_COUNT || n->kind == k) return;
    CommitCurrent();
    n->kind = k;
    MarkDirty();
    PreviewRefresh();
}

static void CloseFindDialog() {
    if (!g_hFind) return;
    FindReadOptions();
    HWND d = g_hFind;
    g_hFind = NULL;
    g_findHits.clear();
    DestroyWindow(d);
    if (IsWindowVisible(g_hwnd) && !g_locked) SetActiveWindow(g_hwnd);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == g_msgTaskbarCreated && g_msgTaskbarCreated) { TrayAdd(); return 0; }

    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        CreateControls(hwnd);
        ApplyTheme();
        DragAcceptFiles(hwnd, TRUE);
        SetTimer(hwnd, TIMER_CHECK, 15000, NULL);
        return 0;

    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) Layout();
        return 0;

    case WM_MOVE:
        if (g_wvCtl) g_wvCtl->NotifyParentWindowPositionChanged();
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT && (HWND)wParam == hwnd) {
            POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
            if (g_splitDrag || InSplitter(pt)) { SetCursor(LoadCursor(NULL, IDC_SIZEWE)); return TRUE; }
        }
        break;
    case WM_LBUTTONDOWN: {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (InSplitter(pt)) {
            RECT lr; GetWindowRect(g_hList, &lr);
            g_splitDrag = true; g_splitX0 = pt.x; g_listW0 = lr.right - lr.left;
            SetCapture(hwnd);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_splitDrag) {
            g_listW = g_listW0 + (GET_X_LPARAM(lParam) - g_splitX0);
            Layout();
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_splitDrag) {
            g_splitDrag = false;
            ReleaseCapture();
            RECT lr; GetWindowRect(g_hList, &lr);
            g_listW = lr.right - lr.left;
            SaveUiDword(L"ListWidth", (DWORD)g_listW);
        }
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lParam;
        mm->ptMinTrackSize.x = S(780);
        mm->ptMinTrackSize.y = S(480);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        HWND c = (HWND)lParam;
        if (c == g_hTitle || c == g_hBody || c == g_hSearch) {   // devre dışı metin kutuları
            SetTextColor(dc, g_pal.muted); SetBkColor(dc, g_pal.edit);
            return (LRESULT)g_brEdit;
        }
        SetTextColor(dc, c == g_hLblDue && !IsWindowEnabled(g_hDueChk) ? g_pal.muted : g_pal.ink);
        SetBkColor(dc, g_pal.bg);
        SetBkMode(dc, TRANSPARENT);
        return (LRESULT)g_brBg;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, g_pal.ink); SetBkColor(dc, g_pal.edit);
        return (LRESULT)g_brEdit;
    }
    case WM_CTLCOLORBTN:
        return (LRESULT)g_brBg;
    case WM_ERASEBKGND: {
        RECT rc; GetClientRect(hwnd, &rc);
        FillRect((HDC)wParam, &rc, g_brBg);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        PaintBoxes(dc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* di = (DRAWITEMSTRUCT*)lParam;
        if (di->CtlType == ODT_BUTTON) { DrawOwnerButton(di); return TRUE; }
        if (di->hwndItem == g_hStatus) { DrawStatusPart(di); return TRUE; }
        if (di->CtlType == ODT_MENU) { DrawKindItem(di); return TRUE; }
        break;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* mi = (MEASUREITEMSTRUCT*)lParam;
        if (mi->CtlType == ODT_MENU) { MeasureKindItem(mi); return TRUE; }
        break;
    }
    case WM_UAHDRAWMENU:
    case WM_UAHDRAWMENUITEM:
        if (HandleMenuBarPaint(hwnd, msg, lParam)) return TRUE;
        break;
    case WM_NCPAINT:
    case WM_NCACTIVATE: {
        LRESULT r = DefWindowProcW(hwnd, msg, wParam, lParam);
        PaintMenuLine(hwnd);
        return r;
    }
    case WM_SETTINGCHANGE:
        if (g_themePref == TH_SYSTEM && lParam && !lstrcmpW((LPCWSTR)lParam, L"ImmersiveColorSet")) ApplyTheme();
        break;

    case WM_TIMER:
        if (wParam == TIMER_SAVE) {
            KillTimer(hwnd, TIMER_SAVE);
            CommitCurrent();
            if (g_dirty) SaveData();
            if (!g_preview && SideVisible()) WvRender();
        } else if (wParam == TIMER_FLASH) {
            KillTimer(hwnd, TIMER_FLASH);
            UpdateStatus();
        } else if (wParam == TIMER_CHECK) {
            CheckReminders();
            InvalidateRect(g_hList, NULL, FALSE);
            UpdateStatus();
            if (!g_locked && !g_ks.noPw && !g_inReminder && !g_unlockOpen) {
                LASTINPUTINFO li = { sizeof(li) };
                if (GetLastInputInfo(&li) && GetTickCount() - li.dwTime > IDLE_LOCK_MS) LockApp();
            }
        }
        return 0;

    case WM_INITMENUPOPUP: {
        HMENU m = (HMENU)wParam;
        CheckMenuItem(m, IDM_AUTOSTART, MF_BYCOMMAND | (IsAutoStart() ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(m, IDM_NOPASS, MF_BYCOMMAND | (g_ks.noPw ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuRadioItem(m, IDM_LANG_BASE, IDM_LANG_BASE + LNG_COUNT - 1, IDM_LANG_BASE + g_lang, MF_BYCOMMAND);
        if (const Note* cn = FindNote(g_curId))
            CheckMenuRadioItem(m, IDM_KIND_BASE, IDM_KIND_BASE + NK_COUNT - 1, IDM_KIND_BASE + cn->kind, MF_BYCOMMAND);
        for (int k = 0; k < NK_COUNT; k++)
            EnableMenuItem(m, IDM_KIND_BASE + k, MF_BYCOMMAND | (FindNote(g_curId) ? MF_ENABLED : MF_GRAYED));
        ModifyMenuW(m, IDM_CHPASS, MF_BYCOMMAND | MF_STRING, IDM_CHPASS, g_ks.noPw ? T(L"Şifre &koy...") : T(L"Şifreyi &değiştir..."));
        CheckMenuItem(m, IDM_PREVIEW, MF_BYCOMMAND | (g_preview ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(m, IDM_MTOGGLE, MF_BYCOMMAND | (SideVisible() ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuRadioItem(m, IDM_THEME_BASE, IDM_THEME_BASE + TH_COUNT - 1, IDM_THEME_BASE + g_themePref, MF_BYCOMMAND);
        UINT en = FindNote(g_curId) ? MF_ENABLED : MF_GRAYED;
        EnableMenuItem(m, IDM_DELETE, MF_BYCOMMAND | en);
        EnableMenuItem(m, IDM_EXPORT, MF_BYCOMMAND | en);
        EnableMenuItem(m, IDM_EXPORTHTML, MF_BYCOMMAND | en);
        EnableMenuItem(m, IDM_EXPORTPDF, MF_BYCOMMAND | en);
        EnableMenuItem(m, IDM_COPYRICH, MF_BYCOMMAND | en);
        EnableMenuItem(m, IDM_PREVIEW, MF_BYCOMMAND | en);
        return 0;
    }

    case WM_DROPFILES: {
        HDROP hd = (HDROP)wParam;
        UINT cnt = DragQueryFileW(hd, 0xFFFFFFFF, NULL, 0);
        for (UINT i = 0; i < cnt; i++) {
            UINT len = DragQueryFileW(hd, i, NULL, 0);
            std::wstring p(len, L'\0');
            DragQueryFileW(hd, i, &p[0], len + 1);
            if (g_locked) g_pendingImports.push_back(p); else ImportFile(p);
        }
        DragFinish(hd);
        if (!g_locked) SaveData();
        return 0;
    }

    case WM_COPYDATA: {
        COPYDATASTRUCT* cd = (COPYDATASTRUCT*)lParam;
        if (cd->dwData == 1 && cd->lpData && cd->cbData >= sizeof(wchar_t)) {
            std::wstring p((const wchar_t*)cd->lpData, cd->cbData / sizeof(wchar_t));
            while (!p.empty() && p.back() == 0) p.pop_back();
            if (!p.empty()) g_pendingImports.push_back(p);
        }
        PostMessageW(hwnd, WM_APP_SHOW, 0, 0);
        return TRUE;
    }

    case WM_APP_SHOW:
        ShowMain();
        return 0;

    case WM_TRAY:
        switch (LOWORD(lParam)) {
        case NIN_SELECT:
        case NIN_KEYSELECT:
        case NIN_BALLOONUSERCLICK:
            PostMessageW(hwnd, WM_APP_SHOW, 0, 0);
            break;
        case WM_CONTEXTMENU: {
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, IDM_TRAY_OPEN, g_locked && !g_ks.noPw ? T(L"Kilidi aç ve göster") : T(L"Göster"));
            if (!g_locked) AppendMenuW(m, MF_STRING, IDM_LOCK, T(L"Kilitle"));
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING, IDM_EXIT, T(L"Çıkış"));
            SetMenuDefaultItem(m, IDM_TRAY_OPEN, FALSE);
            POINT pt; GetCursorPos(&pt);
            SetForegroundWindow(hwnd);
            TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, NULL);
            PostMessageW(hwnd, WM_NULL, 0, 0);
            DestroyMenu(m);
            break;
        }
        }
        return 0;

    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lParam;
        if (nh->hwndFrom == g_hList) {
            if (nh->code == LVN_ITEMCHANGED) {
                NMLISTVIEW* nm = (NMLISTVIEW*)lParam;
                if (!g_rebuilding && (nm->uChanged & LVIF_STATE) && (nm->uNewState & LVIS_SELECTED) &&
                    !(nm->uOldState & LVIS_SELECTED)) {
                    int id = (int)nm->lParam;
                    if (id != g_curId) { CommitCurrent(); LoadNote(id); }
                }
            } else if (nh->code == NM_CUSTOMDRAW) {
                NMLVCUSTOMDRAW* cd = (NMLVCUSTOMDRAW*)lParam;
                if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                    Note* n = FindNote((int)cd->nmcd.lItemlParam);
                    if (n && n->hasDue) cd->clrText = n->due <= NowFT() ? RGB(200, 30, 30) : RGB(0, 90, 170);
                    return CDRF_DODEFAULT;
                }
                return CDRF_DODEFAULT;
            }
        } else if (nh->hwndFrom == g_hDue && nh->code == DTN_DATETIMECHANGE) {
            if (!g_loading) {
                CommitCurrent();
                if (Note* n = FindNote(g_curId)) UpdateListItem(*n);
                MarkDirty();
                PreviewRefresh();
            }
        } else if (nh->hwndFrom == g_hPrev && nh->code == EN_LINK) {
            ENLINK* el = (ENLINK*)lParam;
            if (el->msg == WM_LBUTTONUP) {
                std::wstring url;
                for (const LinkRange& lr : g_links)
                    if (el->chrg.cpMin >= lr.a && el->chrg.cpMin < lr.b) { url = lr.url; break; }
                if (url.empty() && el->chrg.cpMax > el->chrg.cpMin && el->chrg.cpMax - el->chrg.cpMin < 4096) {
                    std::wstring buf(el->chrg.cpMax - el->chrg.cpMin + 1, L'\0');
                    TEXTRANGEW tr; tr.chrg = el->chrg; tr.lpstrText = &buf[0];
                    SendMessageW(g_hPrev, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
                    url = buf.c_str();
                }
                if (!url.empty()) OpenUrl(url);
                return 1;
            }
        }
        break;
    }

    case WM_COMMAND: {
        int id = LOWORD(wParam), code = HIWORD(wParam);
        if (g_locked && id != IDM_TRAY_OPEN && id != IDM_EXIT) return 0;
        switch (id) {
        case IDC_SEARCH:
            if (code == EN_CHANGE) RebuildList();
            return 0;
        case IDC_TITLE:
            if (code == EN_CHANGE && !g_loading) {
                if (Note* n = FindNote(g_curId)) {
                    n->title = GetText(g_hTitle);
                    n->modified = NowFT();
                    UpdateListItem(*n);
                    MarkDirty();
                }
            }
            return 0;
        case IDC_BODY:
            if (code == EN_CHANGE && !g_loading) MarkDirty();
            return 0;
        case IDC_DUECHK:
            if (code == BN_CLICKED && !g_loading) {
                bool on = Button_GetCheck(g_hDueChk) == BST_CHECKED;
                EnableWindow(g_hDue, on);
                if (on) {
                    Note* n = FindNote(g_curId);
                    if (n && (!n->hasDue || n->due <= NowFT())) {
                        bool old = g_loading; g_loading = true;
                        SYSTEMTIME st = FTToLocalST(DefaultDue());
                        DateTime_SetSystemtime(g_hDue, GDT_VALID, &st);
                        g_loading = old;
                    }
                }
                CommitCurrent();
                if (Note* n = FindNote(g_curId)) UpdateListItem(*n);
                MarkDirty();
                if (on) SetFocus(g_hDue);
            }
            return 0;
        case IDM_KIND_BASE + NK_MD: case IDM_KIND_BASE + NK_TXT: case IDM_KIND_BASE + NK_HTML:
        case IDM_KIND_BASE + NK_SQL: case IDM_KIND_BASE + NK_JSON:
            SetNoteKind(id - IDM_KIND_BASE);
            return 0;
        case IDC_BTNNEW: case IDM_NEW: {
            int k = AskNewNoteKind();
            if (k < 0) return 0;
            if (g_preview) SetPreview(false);
            NewNote(T(L"Yeni not"), L"", false, 0, k);
            SetFocus(g_hTitle);
            SendMessageW(g_hTitle, EM_SETSEL, 0, -1);
            return 0;
        }
        case IDC_BTNDEL: case IDM_DELETE:
            DeleteCurrent();
            return 0;
        case IDM_MADD:
            if (g_preview && g_wvState == WV_READY && g_wv) g_wv->PostWebMessageAsJson(L"{\"cmd\":\"addsel\"}");
            else AddMarginFromEditor();
            return 0;
        case IDM_THEME_BASE + TH_SYSTEM: case IDM_THEME_BASE + TH_LIGHT:
        case IDM_THEME_BASE + TH_SEPIA:  case IDM_THEME_BASE + TH_DARK:
            g_themePref = id - IDM_THEME_BASE;
            SaveUiDword(L"Theme", (DWORD)g_themePref);
            ApplyTheme();
            return 0;
        case IDC_LBLDUE:
            if (code == STN_CLICKED && IsWindowEnabled(g_hDueChk)) SendMessageW(g_hDueChk, BM_CLICK, 0, 0);
            return 0;
        case IDC_BTNMARG: case IDM_MTOGGLE:
            ToggleMarginalia();
            return 0;
        case IDC_BTNPREV: case IDM_PREVIEW:
            SetPreview(!g_preview);
            return 0;
        case IDM_SAVE:
            CommitCurrent();
            SaveData();
            return 0;
        case IDM_IMPORT:    ImportDialog(); return 0;
        case IDM_EXPORT:    ExportCurrent(); return 0;
        case IDM_EXPORTALL: ExportAll(); return 0;
        case IDM_EXPORTHTML: ExportHtml(); return 0;
        case IDM_EXPORTPDF:  ExportPdf(); return 0;
        case IDM_LOCK:      LockApp(); return 0;
        case IDM_EXIT:      ExitApp(); return 0;
        case IDM_TRAY_OPEN: PostMessageW(hwnd, WM_APP_SHOW, 0, 0); return 0;
        case IDM_PASTE: case IDM_PASTEPLAIN: {
            HWND f = GetFocus();
            if (f == g_hBody && !g_preview) PasteIntoBody(id == IDM_PASTEPLAIN);
            else if (f == g_hTitle || f == g_hSearch) SendMessageW(f, WM_PASTE, 0, 0);
            return 0;
        }
        case IDM_FMTJSON:   FormatCommand(false); return 0;
        case IDM_FMTSQL:    FormatCommand(true); return 0;
        case IDM_BOLD:      WrapSelection(L"**"); return 0;
        case IDM_ITALIC:    WrapSelection(L"*"); return 0;
        case IDM_SELALL: {
            HWND f = GetFocus();
            if (f == g_hBody || f == g_hTitle || f == g_hSearch || f == g_hPrev) SendMessageW(f, EM_SETSEL, 0, -1);
            return 0;
        }
        case IDM_FINDDLG:   ShowFindDialog(); return 0;
        case IDM_FINDNEXT:  FindStep(false); return 0;
        case IDM_FINDPREV:  FindStep(true); return 0;
        case IDM_COPYRICH:  CopyRich(); return 0;
        case IDM_FIND:
            SetFocus(g_hSearch);
            SendMessageW(g_hSearch, EM_SETSEL, 0, -1);
            return 0;
        case IDM_CHPASS:    if (g_ks.noPw) TogglePasswordless(); else ChangePassword(); return 0;
        case IDM_NOPASS:    TogglePasswordless(); return 0;
        case IDM_LANG_BASE + 0: case IDM_LANG_BASE + 1: case IDM_LANG_BASE + 2: case IDM_LANG_BASE + 3:
        case IDM_LANG_BASE + 4: case IDM_LANG_BASE + 5: case IDM_LANG_BASE + 6:
            ApplyLanguage(id - IDM_LANG_BASE);
            return 0;
        case IDM_RECOVERY:  RecoveryKeyMenu(); return 0;
        case IDM_AUTOSTART: SetAutoStart(!IsAutoStart()); return 0;
        case IDM_ASSOC:     RegisterMdAssociation(); return 0;
        case IDM_OPENDIR:   ShellExecuteW(hwnd, L"open", g_dataDir.c_str(), NULL, NULL, SW_SHOWNORMAL); return 0;
        case IDM_ABOUT:
            DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_ABOUT), hwnd, AboutDlgProc, 0);
            return 0;
        }
        break;
    }

    case WM_CLOSE:
        if (g_exiting) break;
        LockApp();
        return 0;

    case WM_QUERYENDSESSION:
        CommitCurrent();
        SaveData();
        return TRUE;

    case WM_ENDSESSION:
        if (wParam) { SavePlacement(); Shell_NotifyIconW(NIM_DELETE, &g_nid); }
        return 0;

    case WM_DESTROY:
        SecureZeroMemory(&g_ks, sizeof(g_ks));
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ---------------------------------------------------------------------
//  Başlangıç
// ---------------------------------------------------------------------
static void InitPaths() {
    std::wstring exeDir = DirOf(ExePath());
    if (FileExists(exeDir + L"\\portable") || FileExists(exeDir + L"\\portable.txt")) {
        g_dataDir = exeDir + L"\\Veri";
    } else {
        wchar_t p[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, p))) g_dataDir = std::wstring(p) + L"\\KisiselNotDefteri";
        else g_dataDir = exeDir + L"\\Veri";
    }
    CreateDirectoryW(g_dataDir.c_str(), NULL);
    g_dataFile = g_dataDir + L"\\notlar.dat";
    g_bakFile = g_dataDir + L"\\notlar.bak";
}

static uint32_t PeekFlags(const std::vector<BYTE>& f) {
    if (f.size() >= HDR2 && memcmp(f.data(), "KNDF", 4) == 0 && GetU32(&f[4]) == 2) return GetU32(&f[88]);
    return 0;
}

static bool StartupUnlock() {
    // Not dosyası silinmiş ama yedek duruyorsa
    if (!FileExists(g_dataFile) && FileExists(g_bakFile)) {
        if (MessageBoxW(NULL, T(L"Not dosyası bulunamadı, ancak bir yedek dosyası var.\n\n"
                              L"Evet: Yedekten devam et.\n"
                              L"Hayır: Yedeği arşive taşı ve yeni bir defterle başla."),
                        APP_NAME, MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND) == IDYES)
            CopyFileW(g_bakFile.c_str(), g_dataFile.c_str(), FALSE);
        else
            ArchiveData();
    }
    if (!FileExists(g_dataFile)) {
        bool firstEver = !FileExists(g_dataDir + L"\\Arsiv");
        if (!FirstRunSetup(NULL)) return false;
        if (firstEver && !IsAutoStart() &&
            MessageBoxW(NULL, T(L"Hatırlatmaların zamanında çalışabilmesi için uygulama arka planda açık olmalıdır.\n\n"
                              L"Windows açılışında otomatik başlatılsın mı? (Ayarlar menüsünden değiştirebilirsiniz.)"),
                        APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES)
            SetAutoStart(true);
        return true;
    }
    std::vector<BYTE> file;
    if (!ReadFileAll(g_dataFile, file)) {
        std::wstring m = T(L"Veri dosyası okunamadı:\n") + g_dataFile;
        MessageBoxW(NULL, m.c_str(), APP_NAME, MB_ICONERROR);
        return false;
    }
    uint32_t flags = PeekFlags(file);

    // Şifresiz defter: anahtar Windows hesabından alınır
    {
        BYTE dek[32];
        if (LoadDpapiKey(dek)) {
            std::vector<Note> notes;
            KeyState ks{};
            bool mig = false;
            int r = DecryptBlob(file, L"", false, notes, ks, mig, dek);
            if (r != LR_OK) {
                std::vector<BYTE> bak;
                if (ReadFileAll(g_bakFile, bak)) { notes.clear(); r = DecryptBlob(bak, L"", false, notes, ks, mig, dek); if (r == LR_OK) g_dirty = true; }
            }
            SecureZeroMemory(dek, 32);
            if (r == LR_OK && ks.noPw) {
                g_notes.swap(notes);
                g_ks = ks;
                SecureZeroMemory(&ks, sizeof(ks));
                if (g_dirty) SaveData();
                return true;
            }
            g_dirty = false;
            SecureZeroMemory(&ks, sizeof(ks));
        }
    }

    const wchar_t* prompt = (flags & 2)
        ? T(L"Bu defter şifresiz kullanılıyordu ama Windows anahtarı açılamadı (Windows yeniden kurulmuş olabilir). "
          L"\"Şifremi unuttum\" düğmesine basın.")
        : T(L"Notlarınızı açmak için şifrenizi girin.");
    int attempts = 0;
    for (;;) {
        std::wstring pw;
        INT_PTR r0 = AskPasswordEx(NULL, APP_NAME, prompt, true, pw);
        bool recovery = false;
        if (r0 == IDC_FORGOT) {
            int ch = ForgotChoice(NULL, (flags & 1) != 0);
            if (ch == 2) {
                if (!ConfirmReset(NULL)) continue;
                std::wstring dir = ArchiveData();
                std::wstring m = T(L"Eski dosyalar şu klasöre taşındı:\n") + dir;
                MessageBoxW(NULL, m.c_str(), APP_NAME, MB_ICONINFORMATION);
                return FirstRunSetup(NULL);
            }
            if (ch != 1 || !AskRecoveryCode(NULL, pw)) continue;
            recovery = true;
        } else if (r0 != IDOK) {
            return false;
        }
        HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
        std::vector<Note> notes;
        KeyState ks{};
        bool migrated = false;
        int r = DecryptBlob(file, pw, recovery, notes, ks, migrated);
        if (r != LR_OK && r != LR_NOREC) {
            std::vector<BYTE> bak;
            std::vector<Note> n2;
            KeyState ks2{};
            bool mig2 = false;
            if (ReadFileAll(g_bakFile, bak) && DecryptBlob(bak, pw, recovery, n2, ks2, mig2) == LR_OK) {
                SetCursor(c);
                if (MessageBoxW(NULL, T(L"Ana veri dosyası açılamadı (bozulmuş olabilir), ancak yedek dosya açıldı.\n\n"
                                      L"Yedekten devam edilsin mi?"), APP_NAME, MB_YESNO | MB_ICONWARNING) == IDYES) {
                    notes.swap(n2);
                    ks = ks2;
                    migrated = mig2;
                    r = LR_OK;
                    g_dirty = true;
                    // Bozuk dosyayı kenara al ki kayıt sırasında sağlam yedeğin üzerine yazılmasın
                    MoveFileExW(g_dataFile.c_str(), (g_dataDir + L"\\notlar.bozuk.dat").c_str(), MOVEFILE_REPLACE_EXISTING);
                }
            }
            SecureZeroMemory(&ks2, sizeof(ks2));
        }
        SetCursor(c);
        WipeString(pw);
        if (r == LR_NOREC) {
            MessageBoxW(NULL, T(L"Bu defter için kurtarma anahtarı oluşturulmamış."), APP_NAME, MB_ICONWARNING);
            continue;
        }
        if (r == LR_OK) {
            bool wasNoPw = ks.noPw;
            if (recovery) {
                bool ok;
                if (wasNoPw) ok = MakePasswordless(ks);      // şifresiz defteri bu Windows hesabına yeniden bağla
                else { ok = ResetPasswordWith(ks, NULL); ks.noPw = false; }
                if (!ok) { SecureZeroMemory(&ks, sizeof(ks)); return false; }
                g_dirty = true;
            }
            g_notes.swap(notes);
            g_ks = ks;
            SecureZeroMemory(&ks, sizeof(ks));
            if (migrated) g_dirty = true;
            if (g_dirty && !SaveData()) return false;
            if (recovery)
                MessageBoxW(NULL, wasNoPw ? T(L"Defteriniz açıldı ve bu Windows hesabına yeniden bağlandı.")
                                          : T(L"Yeni şifreniz kaydedildi. Kurtarma anahtarınız geçerliliğini koruyor."),
                            APP_NAME, MB_ICONINFORMATION);
            if (migrated && !g_ks.hasRec &&
                MessageBoxW(NULL, T(L"Bu defter için henüz kurtarma anahtarı yok.\n\n"
                                  L"Şimdi oluşturulsun mu? Şifrenizi unutursanız notlarınızı bu anahtarla açabilirsiniz."),
                            APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES)
                CreateRecoveryKey(NULL);
            return true;
        }
        attempts++;
        const wchar_t* msg = recovery ? T(L"Kurtarma anahtarı yanlış.")
                                      : (r == LR_BAD ? T(L"Veri dosyası tanınmadı veya bozuk.") : T(L"Şifre yanlış."));
        MessageBoxW(NULL, msg, APP_NAME, MB_ICONERROR);
        if (attempts >= 3) Sleep(1000 * std::min(attempts - 2, 5));
    }
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow) {
    g_hInst = hInst;
    LoadLang();
    { DWORD v; if (LoadUiDword(L"Marginalia", v)) g_marginsOn = v != 0; if (LoadUiDword(L"ListWidth", v) && v < 4000) g_listW = (int)v;
      if (LoadUiDword(L"Theme", v) && v < TH_COUNT) g_themePref = (int)v; }
    InitPalette();

    // Komut satırı
    bool startTray = false;
    std::vector<std::wstring> files;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i < argc; i++) {
        std::wstring a = argv[i];
        if (a == L"/tray" || a == L"-tray" || a == L"--tray") startTray = true;
        else if (!a.empty()) {
            wchar_t full[MAX_PATH * 2];
            if (GetFullPathNameW(a.c_str(), ARRAYSIZE(full), full, NULL)) files.push_back(full);
        }
    }
    if (argv) LocalFree(argv);

    // Tek örnek: zaten çalışıyorsa ona ilet
    HANDLE mutex = CreateMutexW(NULL, TRUE, L"Local\\KisiselNotDefteri_TekOrnek");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(CLASS_NAME, NULL);
        if (other) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            for (const std::wstring& f : files) {
                COPYDATASTRUCT cds = { 1, (DWORD)((f.size() + 1) * sizeof(wchar_t)), (PVOID)f.c_str() };
                SendMessageW(other, WM_COPYDATA, 0, (LPARAM)&cds);
            }
            if (files.empty()) {
                COPYDATASTRUCT cds = { 2, 0, NULL };
                SendMessageW(other, WM_COPYDATA, 0, (LPARAM)&cds);
            }
        }
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_DATE_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    // Güvenlik: geçerli klasörü DLL arama yolundan çıkar, sistem DLL'lerini tam yoluyla yükle
    SetDllDirectoryW(L"");
    {
        wchar_t sys[MAX_PATH];
        UINT sl = GetSystemDirectoryW(sys, MAX_PATH);
        if (sl > 0 && sl < MAX_PATH) LoadLibraryW((std::wstring(sys) + L"\\Msftedit.dll").c_str());
    }
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    HDC sdc = GetDC(NULL);
    g_dpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(NULL, sdc);

    g_hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    g_hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                  GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    if (!g_hIcon) g_hIcon = LoadIcon(NULL, IDI_APPLICATION);
    if (!g_hIconSm) g_hIconSm = g_hIcon;

    InitPaths();
    if (!StartupUnlock()) { if (mutex) CloseHandle(mutex); return 0; }

    g_fontUI = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, L"Segoe UI");
    // Başlıklar Marginalia ile aynı yazı ailesinde: Georgia
    g_fontTitle = CreateFontW(-MulDiv(14, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                              CLEARTYPE_QUALITY, 0, L"Georgia");
    g_fontHead = CreateFontW(-MulDiv(11, g_dpi, 72), 0, 0, 0, FW_NORMAL, TRUE, 0, 0, DEFAULT_CHARSET, 0, 0,
                             CLEARTYPE_QUALITY, 0, L"Georgia");
    g_fontBody = CreateFontW(-MulDiv(11, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                             CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = g_hIcon;
    wc.hIconSm = g_hIconSm;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = CLASS_NAME;
    RegisterClassExW(&wc);

    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    g_hMenu = BuildMenu();
    HWND hwnd = CreateWindowExW(0, CLASS_NAME, APP_NAME, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, S(1100), S(720), NULL, g_hMenu, hInst, NULL);
    if (!hwnd) return 1;

    ACCEL acc[] = {
        { FCONTROL | FVIRTKEY, 'N', IDM_NEW },     { FCONTROL | FVIRTKEY, 'S', IDM_SAVE },
        { FCONTROL | FVIRTKEY, 'O', IDM_IMPORT },  { FCONTROL | FVIRTKEY, 'E', IDM_EXPORT },
        { FCONTROL | FSHIFT | FVIRTKEY, 'E', IDM_EXPORTHTML }, { FCONTROL | FSHIFT | FVIRTKEY, 'D', IDM_EXPORTPDF },
        { FCONTROL | FVIRTKEY, 'L', IDM_LOCK },    { FCONTROL | FVIRTKEY, 'P', IDM_PREVIEW },
        { FCONTROL | FVIRTKEY, 'F', IDM_FINDDLG }, { FCONTROL | FVIRTKEY, 'A', IDM_SELALL },
        { FCONTROL | FSHIFT | FVIRTKEY, 'F', IDM_FIND }, { FCONTROL | FSHIFT | FVIRTKEY, 'C', IDM_COPYRICH },
        { FVIRTKEY, VK_F3, IDM_FINDNEXT },         { FSHIFT | FVIRTKEY, VK_F3, IDM_FINDPREV },
        { FCONTROL | FVIRTKEY, 'B', IDM_BOLD },    { FCONTROL | FVIRTKEY, 'I', IDM_ITALIC },
        { FCONTROL | FVIRTKEY, 'Q', IDM_EXIT },    { FVIRTKEY, VK_F5, IDM_PREVIEW },
        { FCONTROL | FVIRTKEY, 'V', IDM_PASTE },   { FCONTROL | FSHIFT | FVIRTKEY, 'V', IDM_PASTEPLAIN },
        { FCONTROL | FSHIFT | FVIRTKEY, 'J', IDM_FMTJSON }, { FCONTROL | FSHIFT | FVIRTKEY, 'Q', IDM_FMTSQL },
        { FCONTROL | FSHIFT | FVIRTKEY, 'M', IDM_MADD },   { FVIRTKEY, VK_F7, IDM_MTOGGLE },
    };
    g_hAccel = CreateAcceleratorTableW(acc, ARRAYSIZE(acc));

    TrayAdd();
    InitWebView();
    RebuildList();
    LoadNote(g_notes.empty() ? -1 : g_notes.front().id);
    RebuildList();
    UpdateStatus();
    if (g_dirty) SaveData();

    if (startTray && files.empty()) {
        g_locked = true;   // veriler bellekte, arayüz kilitli; hatırlatmalar çalışır
    } else {
        WINDOWPLACEMENT wp;
        if (LoadPlacement(wp)) {
            wp.showCmd = wp.showCmd == SW_SHOWMAXIMIZED ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
            SetWindowPlacement(hwnd, &wp);
        } else {
            ShowWindow(hwnd, nCmdShow == SW_SHOWMINIMIZED || nCmdShow == SW_MINIMIZE ? SW_SHOWNORMAL : nCmdShow);
        }
        UpdateWindow(hwnd);
        g_pendingImports = files;
        ProcessImports();
    }
    CheckReminders();

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        // Bul penceresi: F3 ana pencereye, diğer tuşlar pencerenin kendisine (Ctrl+V vb. kutuda çalışsın)
        if (g_hFind && (m.hwnd == g_hFind || IsChild(g_hFind, m.hwnd))) {
            if (m.message == WM_KEYDOWN && m.wParam == VK_F3) {
                FindStep(GetKeyState(VK_SHIFT) < 0);
                continue;
            }
            if (IsDialogMessageW(g_hFind, &m)) continue;
            TranslateMessage(&m);
            DispatchMessageW(&m);
            continue;
        }
        if (!g_hAccel || !TranslateAcceleratorW(g_hwnd, g_hAccel, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    if (g_hAccel) DestroyAcceleratorTable(g_hAccel);
    CoUninitialize();
    if (mutex) CloseHandle(mutex);
    return 0;
}
