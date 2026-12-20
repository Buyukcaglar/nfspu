/* host_win.h. The About box and the colour handling follow the owner's Civ64 (host_win32.c). */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "host_win.h"

#define W2(s) L##s
#define W(s) W2(s)
#define ABOUT_URL L"https://github.com/Buyukcaglar/nfspu"
#define ID_ICON 201
#define ID_LINK 202
#define ID_LICENSE 203
#define SC_ABOUT 0x1080u
#define PUMP_TIMER 0x4E46u

#define DARK_BG RGB(32, 32, 32)
#define DARK_FIELD RGB(43, 43, 43)
#define DARK_TEXT RGB(255, 255, 255)
#define DARK_LINK RGB(96, 205, 255)

static HWND g_main;
static WNDPROC g_prev;
static void (*g_pump)(void);
static int g_loops;                     /* Windows' own loops now running on the window's thread */

/* ---- light or dark: the system's app mode ------------------------------------------------------
 * Title bars use DWM's documented attribute. The window menu and the scroll bars need functions uxtheme
 * exports by number only (135 SetPreferredAppMode, 133 AllowDarkModeForWindow, 104
 * RefreshImmersiveColorPolicyState, 136 FlushMenuThemes; from Windows 10 1903): used only when all four
 * are there, otherwise those parts stay light. */
typedef int (WINAPI *ModeFn)(int);
typedef BOOL (WINAPI *AllowFn)(HWND, BOOL);
typedef void (WINAPI *VoidFn)(void);
static ModeFn ux_mode;
static AllowFn ux_allow;
static VoidFn ux_refresh, ux_flush;
static DWORD g_build;

static int dark_wanted(void) {
    DWORD v = 1, n = sizeof v;
    const char *test = getenv("NFS5_THEME");     /* dark or light (testing) */
    if (test) return !strcmp(test, "dark");
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                        L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &v, &n) == ERROR_SUCCESS && v == 0;
}
static int theme_message(UINT msg, LPARAM l) {
    return msg == WM_SETTINGCHANGE && l && CompareStringOrdinal((LPCWCH)l, -1, L"ImmersiveColorSet", -1, TRUE) == CSTR_EQUAL;
}
static void menus_theme(void) {
    if (!ux_mode) return;
    ux_mode(dark_wanted() ? 2 : 3);     /* ForceDark, ForceLight */
    ux_refresh();
    ux_flush();
}
static void window_theme(HWND h, int dark) {
    BOOL on = dark;
    if (ux_allow) ux_allow(h, on);
    if (g_build >= 17763) DwmSetWindowAttribute(h, g_build >= 18985 ? 20 : 19, &on, sizeof on);
}
void host_theme_init(void) {
    typedef LONG (WINAPI *VersionFn)(OSVERSIONINFOW *);
    OSVERSIONINFOW v;
    VersionFn fn = (VersionFn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    HMODULE ux;
    memset(&v, 0, sizeof v);
    v.dwOSVersionInfoSize = sizeof v;
    if (fn && fn(&v) == 0 && v.dwMajorVersion >= 10) g_build = v.dwBuildNumber;
    if (g_build >= 18362 && (ux = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32)) != NULL) {
        ux_mode = (ModeFn)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(135));
        ux_allow = (AllowFn)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(133));
        ux_refresh = (VoidFn)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(104));
        ux_flush = (VoidFn)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(136));
        if (!ux_mode || !ux_allow || !ux_refresh || !ux_flush) { ux_mode = NULL; ux_allow = NULL; }
    }
    menus_theme();
}

/* ---- dialogs ----------------------------------------------------------------------------------- */
typedef struct Tmpl { DWORD align; WORD buf[2048]; unsigned n; } Tmpl;
typedef struct Box {
    const wchar_t *license;             /* the About box's scrolling text; NULL in a message box */
    int dark;
    HBRUSH bg, field;
    HICON icon;
} Box;

static void t_word(Tmpl *t, WORD w) { if (t->n < sizeof t->buf / sizeof t->buf[0]) t->buf[t->n++] = w; }
static void t_dword(Tmpl *t, DWORD d) { t_word(t, LOWORD(d)); t_word(t, HIWORD(d)); }
static void t_str(Tmpl *t, const wchar_t *s) { do t_word(t, (WORD)*s); while (*s++); }
static void t_item(Tmpl *t, DWORD style, int x, int y, int w, int h, WORD id, WORD cls, const wchar_t *text) {
    if (t->n & 1) t_word(t, 0);
    t_dword(t, style | WS_CHILD | WS_VISIBLE);
    t_dword(t, 0);
    t_word(t, (WORD)x); t_word(t, (WORD)y); t_word(t, (WORD)w); t_word(t, (WORD)h);
    t_word(t, id);
    t_word(t, 0xFFFF); t_word(t, cls);
    t_str(t, text);
    t_word(t, 0);
}
static void t_dialog(Tmpl *t, int items, int w, int h, const wchar_t *title) {
    memset(t, 0, sizeof *t);
    t_dword(t, DS_MODALFRAME | DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t_dword(t, 0);
    t_word(t, (WORD)items);
    t_word(t, 0); t_word(t, 0); t_word(t, (WORD)w); t_word(t, (WORD)h);
    t_word(t, 0); t_word(t, 0);
    t_str(t, title);
    t_word(t, 9);
    t_str(t, L"Segoe UI");
}

static void box_theme(HWND dlg, Box *b) {
    HWND c = GetDlgItem(dlg, ID_LICENSE);
    b->dark = dark_wanted();
    window_theme(dlg, b->dark);
    if (c) {                            /* its scroll bar */
        if (ux_allow) ux_allow(c, b->dark);
        SetWindowTheme(c, b->dark ? L"DarkMode_Explorer" : NULL, NULL);
        SendMessageW(c, WM_THEMECHANGED, 0, 0);
    }
}
/* the OK button: Windows has no dark push button of its own, so it is drawn here */
static void draw_button(const DRAWITEMSTRUCT *di, const Box *b) {
    RECT r = di->rcItem;
    wchar_t text[32] = L"";
    int pressed = (di->itemState & ODS_SELECTED) != 0, focus = (di->itemState & ODS_FOCUS) != 0;
    HGDIOBJ old = SelectObject(di->hDC, (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0));
    GetWindowTextW(di->hwndItem, text, 32);
    if (b->dark) {
        HBRUSH face = CreateSolidBrush(pressed ? RGB(45, 45, 45) : RGB(60, 60, 60));
        HBRUSH edge = CreateSolidBrush(focus ? DARK_LINK : RGB(100, 100, 100));
        FillRect(di->hDC, &r, face);
        FrameRect(di->hDC, &r, edge);
        DeleteObject(face);
        DeleteObject(edge);
        SetTextColor(di->hDC, DARK_TEXT);
    } else {
        HTHEME th = OpenThemeData(di->hwndItem, L"BUTTON");
        FillRect(di->hDC, &r, GetSysColorBrush(COLOR_BTNFACE));
        if (th) {
            DrawThemeBackground(th, di->hDC, BP_PUSHBUTTON, pressed ? PBS_PRESSED : PBS_DEFAULTED, &r, NULL);
            CloseThemeData(th);
        } else DrawFrameControl(di->hDC, &r, DFC_BUTTON, DFCS_BUTTONPUSH | (pressed ? DFCS_PUSHED : 0u));
        SetTextColor(di->hDC, GetSysColor(COLOR_BTNTEXT));
        if (focus && !(di->itemState & ODS_NOFOCUSRECT)) { RECT f = r; InflateRect(&f, -3, -3); DrawFocusRect(di->hDC, &f); }
    }
    SetBkMode(di->hDC, TRANSPARENT);
    DrawTextW(di->hDC, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(di->hDC, old);
}

static INT_PTR CALLBACK box_proc(HWND dlg, UINT msg, WPARAM w, LPARAM l) {
    Box *b = (Box *)GetWindowLongPtrW(dlg, DWLP_USER);
    if (msg == WM_INITDIALOG) {
        RECT r = {0, 0, 28, 0};
        b = (Box *)l;
        SetWindowLongPtrW(dlg, DWLP_USER, l);
        MapDialogRect(dlg, &r);
        b->icon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, r.right, r.right, 0);
        if (b->icon) SendDlgItemMessageW(dlg, ID_ICON, STM_SETICON, (WPARAM)b->icon, 0);
        if (b->license) SetDlgItemTextW(dlg, ID_LICENSE, b->license);
        b->bg = CreateSolidBrush(DARK_BG);
        b->field = CreateSolidBrush(DARK_FIELD);
        box_theme(dlg, b);
        SetFocus(GetDlgItem(dlg, IDOK));
        return FALSE;                   /* the focus was set */
    }
    if (!b) return FALSE;
    if (theme_message(msg, l)) {
        box_theme(dlg, b);
        RedrawWindow(dlg, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
        return FALSE;
    }
    switch (msg) {
    case WM_DESTROY:
        DeleteObject(b->bg);
        DeleteObject(b->field);
        if (b->icon) DestroyIcon(b->icon);
        SetWindowLongPtrW(dlg, DWLP_USER, 0);
        break;
    case WM_DRAWITEM:
        if (w == IDOK) { draw_button((const DRAWITEMSTRUCT *)l, b); return TRUE; }
        break;
    case WM_CTLCOLORDLG:
        if (b->dark) return (INT_PTR)b->bg;
        break;
    case WM_CTLCOLORSTATIC: {
        int id = GetDlgCtrlID((HWND)l);
        if (!b->dark && id != ID_LINK) break;
        SetTextColor((HDC)w, id == ID_LINK ? (b->dark ? DARK_LINK : RGB(0, 0, 204)) : DARK_TEXT);
        SetBkColor((HDC)w, !b->dark ? GetSysColor(COLOR_BTNFACE) : id == ID_LICENSE ? DARK_FIELD : DARK_BG);
        return (INT_PTR)(!b->dark ? GetSysColorBrush(COLOR_BTNFACE) : id == ID_LICENSE ? b->field : b->bg);
    }
    case WM_SETCURSOR:
        if (GetDlgCtrlID((HWND)w) == ID_LINK) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32649)));      /* IDC_HAND */
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if (LOWORD(w) == ID_LINK && HIWORD(w) == STN_CLICKED) ShellExecuteW(dlg, L"open", ABOUT_URL, NULL, NULL, SW_SHOWNORMAL);
        else if (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL) EndDialog(dlg, 1);
        else break;
        return TRUE;
    }
    return FALSE;
}

/* ---- the About box -----------------------------------------------------------------------------
 * The licence texts are the repository's own files (res/nfspu.rc.in). Their lines are joined to
 * paragraphs, so that the box wraps them, and the few Markdown marks are left out. */
static size_t add_text(wchar_t *out, size_t k, size_t cap, int res) {
    HMODULE m = GetModuleHandleW(NULL);
    HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(res), MAKEINTRESOURCEW(10));        /* RT_RCDATA */
    const char *t = r ? (const char *)LockResource(LoadResource(m, r)) : NULL;
    int n = t ? (int)SizeofResource(m, r) : 0, i, len, bol = 1;
    wchar_t *s;
    if (!n || !(s = (wchar_t *)malloc(((size_t)n + 1) * sizeof *s))) return k;
    len = MultiByteToWideChar(CP_UTF8, 0, t, n, s, n);
    s[len] = 0;
    for (i = 0; i < len && k + 4 < cap; i++) {
        wchar_t ch = s[i];
        if (ch == '\r' || ch == '`') continue;
        if (bol && ch == '#') { while (s[i + 1] == '#' || s[i + 1] == ' ') i++; bol = 0; continue; }
        if (ch == '\n') {
            int j = i + 1;
            while (s[j] == '\r') j++;
            if (!bol && s[j] && s[j] != '\n' && s[j] != '-' && s[j] != '#') out[k++] = ' ';
            else { out[k++] = '\r'; out[k++] = '\n'; }
            bol = 1;
            continue;
        }
        bol = 0;
        out[k++] = ch;
    }
    free(s);
    out[k++] = '\r'; out[k++] = '\n';
    out[k] = 0;
    return k;
}

static void loop_begin(void) { if (g_main && !g_loops++) SetTimer(g_main, PUMP_TIMER, 5, NULL); }
static void loop_end(void) { if (g_main && g_loops && !--g_loops) KillTimer(g_main, PUMP_TIMER); }

static void about(HWND owner) {
    static int open;
    static wchar_t text[32768];
    size_t k = 0, cap = sizeof text / sizeof text[0];
    Tmpl t;
    Box b;
    int res;
    if (open) return;
    open = 1;
    for (res = 2; res <= 4; res++) k = add_text(text, k, cap, res);
    memset(&b, 0, sizeof b);
    b.license = text;
    t_dialog(&t, 8, 270, 204, L"About " W(HOST_TITLE) L" v" W(NFSPU_VERSION));
    t_item(&t, SS_ICON, 10, 8, 28, 28, ID_ICON, 0x82, L"");
    t_item(&t, SS_LEFT, 48, 8, 212, 9, 0xFFFF, 0x82, L"Windows version by Onur BUYUKCAGLAR");
    t_item(&t, SS_LEFT, 48, 19, 212, 9, 0xFFFF, 0x82, L"with Anthropic Claude AI assistance");
    t_item(&t, SS_LEFT | SS_NOTIFY, 48, 30, 140, 9, ID_LINK, 0x82, ABOUT_URL);
    t_item(&t, SS_LEFT, 48, 40, 212, 9, 0xFFFF, 0x82, L"Translated from Verok's patch v1.0.6, \x00A9 Verok");
    t_item(&t, SS_LEFT, 10, 50, 250, 9, 0xFFFF, 0x82, L"Licenses:");
    t_item(&t, WS_BORDER | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 10, 61, 250, 114, ID_LICENSE, 0x81, L"");
    t_item(&t, WS_TABSTOP | BS_OWNERDRAW, 210, 182, 50, 15, IDOK, 0x80, L"OK");
    loop_begin();
    DialogBoxIndirectParamW(GetModuleHandleW(NULL), (LPCDLGTEMPLATEW)t.buf, owner, box_proc, (LPARAM)&b);
    loop_end();
    open = 0;
}

void host_message(const char *text) {
    wchar_t w[1500];
    Tmpl t;
    Box b;
    RECT r = {0, 0, 400, 0};            /* the text's 228 dialog units at 100% (7 by 15 pixels for 4 by 8 units) */
    HDC dc = GetDC(NULL);
    HFONT f = CreateFontW(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Segoe UI");
    HGDIOBJ old = SelectObject(dc, f);
    int h;
    if (!MultiByteToWideChar(CP_UTF8, 0, text, -1, w, 1500)) w[1499] = 0;
    DrawTextW(dc, w, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(f);
    ReleaseDC(NULL, dc);
    h = r.bottom * 8 / 15 + 12;
    if (h < 32) h = 32;
    memset(&b, 0, sizeof b);
    t_dialog(&t, 3, 290, h + 38, W(HOST_TITLE));
    t_item(&t, SS_ICON, 10, 10, 28, 28, ID_ICON, 0x82, L"");
    t_item(&t, SS_LEFT | SS_NOPREFIX, 48, 10, 232, h, 0xFFFF, 0x82, w);
    t_item(&t, WS_TABSTOP | BS_OWNERDRAW, 230, h + 16, 50, 15, IDOK, 0x80, L"OK");
    MessageBeep(MB_ICONERROR);
    DialogBoxIndirectParamW(GetModuleHandleW(NULL), (LPCDLGTEMPLATEW)t.buf, NULL, box_proc, (LPARAM)&b);
}

/* ---- the game's window --------------------------------------------------------------------------- */
static LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    LRESULT r;
    switch (msg) {
    case WM_SYSCOMMAND:
        if ((w & 0xFFF0) == SC_ABOUT) { about(h); return 0; }
        if ((w & 0xFFF0) == SC_KEYMENU && l == ' ') return DefWindowProcW(h, msg, w, l);    /* Alt+Space: SDL would drop it */
        break;
    case WM_TIMER:
        if (w == PUMP_TIMER) { if (g_pump) g_pump(); return 0; }
        break;
    case WM_ENTERSIZEMOVE: case WM_ENTERMENULOOP: loop_begin(); break;
    case WM_EXITSIZEMOVE: case WM_EXITMENULOOP: loop_end(); break;
    }
    r = CallWindowProcW(g_prev, h, msg, w, l);
    if (theme_message(msg, l)) { menus_theme(); window_theme(h, dark_wanted()); }
    return r;
}
void host_window(void *hwnd, void (*pump)(void)) {
    HWND h = (HWND)hwnd;
    HMENU m = GetSystemMenu(h, FALSE);
    g_main = h;
    g_pump = pump;
    if (m) {                            /* above Close */
        InsertMenuW(m, SC_CLOSE, MF_BYCOMMAND | MF_STRING, SC_ABOUT, L"&About\u2026");
        InsertMenuW(m, SC_CLOSE, MF_BYCOMMAND | MF_SEPARATOR, 0, NULL);
    }
    g_prev = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)main_proc);
    window_theme(h, dark_wanted());
    SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}
void host_window_size(int *w, int *h) {
    RECT a;
    int dpi = (int)GetDpiForSystem(), x = MulDiv(1280, dpi, 96), y = MulDiv(720, dpi, 96);
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0)) {
        int mw = (a.right - a.left) * 9 / 10, mh = (a.bottom - a.top) * 9 / 10;
        if (x > mw) { y = MulDiv(y, mw, x); x = mw; }
        if (y > mh) { x = MulDiv(x, mh, y); y = mh; }
    }
    *w = x; *h = y;
}
#endif
