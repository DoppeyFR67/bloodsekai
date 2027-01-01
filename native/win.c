// The PC's side: a window, the graphics card's video decoder (Media Foundation), pictures on the screen the moment they are ready (Direct3D 11, tearing allowed), mouse and keys of this window.
// Two threads: `ui` owns the window and its messages; whoever calls win_show decodes and draws. What the hands do waits in a small list until win_event takes it.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define CINTERFACE
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "far.h"
#include "ui.h"
#define DROP(p) do { if (p) { IUnknown_Release((IUnknown *)(p)); (p) = NULL; } } while (0)

// ---- what the hands did
#define ROOM 1024
static CRITICAL_SECTION lock, gfx; static CONDITION_VARIABLE some; static WinEvent list[ROOM]; static unsigned head, count; static int closed;
static void put(WinEvent e) {
    EnterCriticalSection(&lock); WinEvent *last = count ? &list[(head + count - 1) % ROOM] : NULL;
    if (e.kind == WIN_MOVE && last && last->kind == WIN_MOVE) *last = e;   // (only the newest place counts)
    else if (count < ROOM) list[(head + count++) % ROOM] = e;
    LeaveCriticalSection(&lock); WakeConditionVariable(&some);
}
int32_t win_event(WinEvent *out, uint32_t wait_ms) {
    EnterCriticalSection(&lock); if (!count && !closed) SleepConditionVariableCS(&some, &lock, wait_ms); int r = 0;
    if (count) { *out = list[head]; head = (head + 1) % ROOM; count--; r = 1; } else if (closed) r = -1; LeaveCriticalSection(&lock); return r;
}
void win_skip(uint32_t seq) { put((WinEvent){ .kind = WIN_ACK, .a = seq }); }
void win_drop(void) { EnterCriticalSection(&lock); count = 0; LeaveCriticalSection(&lock); }

// ---- the window
static HWND win; static HCURSOR pointer; static int hold = 1, full, width, height, vw = 3840, vh = 2160; static WINDOWPLACEMENT before = { sizeof before }; static BYTE down[512]; static HHOOK hook; static HANDLE ready; static int resized, held, greeted, asleep;
static CRITICAL_SECTION uil; static UiState ui = { .text = L"Looking for the Mac", .stats = 1, .scale = 1 };   // what the bar and the overview show; changed only inside `uil`
#define EDIT(what) do { EnterCriticalSection(&uil); what; LeaveCriticalSection(&uil); if (win) PostMessageW(win, WM_APP + 2, 0, 0); } while (0)
static UiState look(void) { EnterCriticalSection(&uil); UiState s = ui; LeaveCriticalSection(&uil); return s; }
static int under(int x, int y) { UiState s = look(); return ui_at(&s, width, height, x, y); }
static int page(void) { UiState s = look(); return ui_page(&s); }
static void log_line(const char *f, ...) { if (!getenv("BLOODSEKAI_LOG")) return; va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); fflush(stderr); }
static void let_go(void) { memset(down, 0, sizeof down); put((WinEvent){ .kind = WIN_RELEASE }); }

// What is remembered from one time to the next: %USERPROFILE%\.config\bloodsekai\settings.ini
static const WCHAR *ini(void) { static WCHAR p[MAX_PATH]; if (!p[0]) { DWORD n = GetEnvironmentVariableW(L"USERPROFILE", p, MAX_PATH - 60); if (n >= MAX_PATH - 60) n = 0; wcscpy(p + n, L"\\.config\\bloodsekai\\settings.ini"); } return p; }
static int recall(const WCHAR *k, int other) { return (int)GetPrivateProfileIntW(L"bloodsekai", k, other, ini()); }
static void keep_in_mind(const WCHAR *k, const WCHAR *v) { WritePrivateProfileStringW(L"bloodsekai", k, v, ini()); }

/// Where in the window the picture is: as large as fits below the bar, black around it.
static RECT place(void) { UiState s = { .full = full, .scale = ui.scale }; int top = ui_top(&s), w = width, h = max(1, height - top); if (w * (long long)vh > (long long)h * vw) w = (int)((long long)h * vw / vh); else h = (int)((long long)w * vh / vw); RECT r = { (width - w) / 2, top + (height - top - h) / 2, 0, 0 }; r.right = r.left + w; r.bottom = r.top + h; return r; }
static WinEvent at(uint32_t kind, int x, int y) { RECT r = place(); float fx = (x - r.left + .5f) / max(1, r.right - r.left), fy = (y - r.top + .5f) / max(1, r.bottom - r.top); return (WinEvent){ .kind = kind, .x = min(1, max(0, fx)), .y = min(1, max(0, fy)) }; }
static void fill(int on) {
    if (on == full) return; if (on) GetWindowPlacement(win, &before); full = on; EDIT(ui.full = on; ui.bar = on; ui.near_top = 0); keep_in_mind(L"full", on ? L"1" : L"0");
    if (on) { MONITORINFO m = { sizeof m }; GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &m); SetWindowLongPtrW(win, GWL_STYLE, WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | (GetWindowLongPtrW(win, GWL_STYLE) & WS_VISIBLE)); SetWindowPos(win, getenv("BLOODSEKAI_LOG") ? HWND_BOTTOM : HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOACTIVATE); SetTimer(win, 4, 2500, NULL); }
    else { SetWindowLongPtrW(win, GWL_STYLE, WS_OVERLAPPEDWINDOW | (GetWindowLongPtrW(win, GWL_STYLE) & WS_VISIBLE)); SetWindowPlacement(win, &before); SetWindowPos(win, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED); }
}
/// The overview, with small pictures that are made anew all the time while it is open.
static void home(int on) { if (on) { let_go(); put((WinEvent){ .kind = WIN_SHOTS }); SetTimer(win, 5, 1500, NULL); } else KillTimer(win, 5); EDIT(ui.home = on); }
static void choose(uint32_t id) { UiState s = look(); let_go(); hold = 1; if (id != s.current) put((WinEvent){ .kind = WIN_CHOOSE, .a = id }); for (int i = 0; i < s.n; i++) if (s.list[i].id == id && !(s.list[i].marks & 2)) keep_in_mind(L"screen", s.list[i].name); home(0); }
static void by_number(int i) { UiState s = look(); if (i >= 0 && i < s.n) choose(s.list[i].id); }
static void next_one(int step) { UiState s = look(); for (int i = 0; i < s.n; i++) if (s.list[i].id == s.current) { by_number((i + step + s.n) % s.n); return; } }
static void act(int id) {
    if (id >= UI_CARD) by_number(id - UI_CARD); else if (id >= UI_TAB) by_number(id - UI_TAB); else switch (id) {
    case UI_HOME: home(!look().home); break; case UI_BACK: if (look().home) home(0); break; case UI_NEW: choose(0); break; case UI_FULL: PostMessageW(win, WM_APP + 1, 0, 0); break; case UI_CLOSE: PostMessageW(win, WM_CLOSE, 0, 0); break;
    case UI_MIN: let_go(); ShowWindow(win, SW_MINIMIZE); break; case UI_MAX: ShowWindow(win, IsZoomed(win) ? SW_RESTORE : SW_MAXIMIZE); break;
    case UI_PC_KEYS: case UI_MAC_KEYS: EDIT(ui.mac_keys = id == UI_MAC_KEYS); keep_in_mind(L"mac_keys", id == UI_MAC_KEYS ? L"1" : L"0"); put((WinEvent){ .kind = WIN_KEYS, .a = id == UI_PC_KEYS }); break;
    case UI_STATS: EDIT(ui.stats = !ui.stats); keep_in_mind(L"stats", look().stats ? L"1" : L"0"); break; }
}
/// Every key while the window is in front, also those Windows would keep (Windows key, Alt+Tab). With Ctrl+Alt+Shift: 1 to 9 and the arrows another screen, S the overview, F window or whole screen, Z keys and mouse stay here until one clicks into the picture, Q the end.
static int pressed(int i, int vk) { return down[i] || GetAsyncKeyState(vk) < 0; }
static LRESULT CALLBACK keys(int code, WPARAM w, LPARAM l) {
    if (code != HC_ACTION || GetForegroundWindow() != win) return CallNextHookEx(NULL, code, w, l);
    KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)l; int on = w == WM_KEYDOWN || w == WM_SYSKEYDOWN; if (k->scanCode == 0x21D) return hold ? 1 : CallNextHookEx(NULL, code, w, l);   // (the Ctrl that Windows makes up for AltGr)
    uint32_t scan = (k->scanCode & 0xFF) | (k->flags & LLKHF_EXTENDED ? 0xE000 : 0); if (scan == 0xE036) scan = 0x36; /* (Windows calls the right Shift an extended key, no other place does) */ int i = (scan & 0xFF) | (scan & 0xE000 ? 256 : 0);
    int ctrl = pressed(0x1D, VK_LCONTROL) || pressed(0x11D, VK_RCONTROL), alt = pressed(0x38, VK_LMENU) || pressed(0x138, VK_RMENU), shift = pressed(0x2A, VK_LSHIFT) || pressed(0x36, VK_RSHIFT);
    if (on && ctrl && alt && shift) { UINT v = k->vkCode; int step = v == VK_RIGHT ? 1 : v == VK_LEFT ? -1 : 0, n = v >= '1' && v <= '9' ? (int)(v - '0') : 0; if (v == 'F' || v == 'Z' || v == 'Q' || v == 'S' || step || n) { let_go(); if (v == 'Z') hold = 0; else PostMessageW(win, WM_APP + 3, v, step ? step : n); return 1; } }
    if (!hold || page()) { if (on && k->vkCode == VK_ESCAPE && page()) { PostMessageW(win, WM_APP + 3, VK_ESCAPE, 0); return 1; } return CallNextHookEx(NULL, code, w, l); }
    int again = on && down[i]; if (!on && !down[i]) return CallNextHookEx(NULL, code, w, l);   // (pressed before the window was in front: Windows gets the end of it)
    down[i] = (BYTE)on; put((WinEvent){ .kind = WIN_KEY, .a = scan, .b = on, .c = again }); return 1;
}
static int draw(void);
static void button(uint32_t n, int on, LPARAM l) {
    int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l), id = under(x, y);
    if (on && !held && id != UI_VIDEO) { if (!n) { EDIT(ui.down = ui.hover = id); SetCapture(win); } return; }
    if (!on && !held) { int was = look().down; if (!n && was) { EDIT(ui.down = 0); ReleaseCapture(); if (was == id) act(id); } return; }
    if (on && !hold) { hold = 1; return; } if (on) { if (!held++) SetCapture(win); } else if (!--held) ReleaseCapture();
    WinEvent e = at(WIN_BUTTON, x, y); e.a = n; e.b = on; put(e);
}
static void moved(int x, int y) {
    TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, win, 0 }; TrackMouseEvent(&t); UiState s = look(); int id = held ? UI_VIDEO : ui_at(&s, width, height, x, y), near_top = full && !held && y < 90 * s.scale;
    if (id != s.hover || near_top != s.near_top) EDIT(ui.hover = id; ui.near_top = near_top);
    // Whole screen: the bar comes when the pointer rests on the red mark at the top, so that the Mac's menus stay easy to reach. It goes when the pointer goes.
    int on_mark = full && !held && !s.bar && y < 6 * s.scale && abs(x - width / 2) < 90 * s.scale; static int resting; if (on_mark != resting) { resting = on_mark; if (on_mark) SetTimer(win, 3, 180, NULL); else KillTimer(win, 3); }
    if (full && s.bar) { if (y > 60 * s.scale) SetTimer(win, 4, 500, NULL); else KillTimer(win, 4); }
    if (hold && id == UI_VIDEO) put(at(WIN_MOVE, x, y));
}
static int edge(void) { UINT d = GetDpiForWindow(win); return GetSystemMetricsForDpi(SM_CYSIZEFRAME, d) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, d); }
static LRESULT CALLBACK message(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    // Our own bar instead of Windows' title, everything else (shadow, snapping, sizing at the edges) stays as it is.
    case WM_NCCALCSIZE: if (w) { if (full) return 0; NCCALCSIZE_PARAMS *p = (NCCALCSIZE_PARAMS *)l; LONG top = p->rgrc[0].top; DefWindowProcW(h, m, w, l); p->rgrc[0].top = top + (IsZoomed(h) && win ? edge() : 0); return 0; } break;
    case WM_NCHITTEST: { LRESULT r = DefWindowProcW(h, m, w, l); if (r != HTCLIENT || full) return r; POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ScreenToClient(h, &p); if (!IsZoomed(h) && p.y < 5 * ui.scale) return p.x < 12 ? HTTOPLEFT : p.x > width - 12 ? HTTOPRIGHT : HTTOP; int id = under(p.x, p.y); return id == UI_BAR ? HTCAPTION : id == UI_MAX ? HTMAXBUTTON : HTCLIENT; }
    case WM_NCMOUSEMOVE: { TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE | TME_NONCLIENT, h, 0 }; TrackMouseEvent(&t); int id = w == HTMAXBUTTON ? UI_MAX : 0; if (look().hover != id) EDIT(ui.hover = id); break; }
    case WM_NCLBUTTONDOWN: if (w == HTMAXBUTTON) { EDIT(ui.down = UI_MAX); return 0; } break;
    case WM_NCLBUTTONUP: if (w == HTMAXBUTTON) { int was = look().down; EDIT(ui.down = 0); if (was == UI_MAX) act(UI_MAX); return 0; } break;
    case WM_NCMOUSELEAVE: case WM_MOUSELEAVE: EDIT(ui.hover = 0; ui.near_top = 0; if (m == WM_NCMOUSELEAVE) ui.down = 0); if (full && look().bar) SetTimer(h, 4, 700, NULL); return 0;
    case WM_GETMINMAXINFO: { MINMAXINFO *i = (MINMAXINFO *)l; i->ptMinTrackSize.x = (LONG)(620 * ui.scale); i->ptMinTrackSize.y = (LONG)(420 * ui.scale); return 0; }
    case WM_DPICHANGED: { RECT *r = (RECT *)l; EDIT(ui.scale = LOWORD(w) / 96.f); if (!full) SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_MOUSEMOVE: moved(GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: button(0, m == WM_LBUTTONDOWN, l); return 0;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: button(1, m == WM_RBUTTONDOWN, l); return 0;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: button(2, m == WM_MBUTTONDOWN, l); return 0;
    case WM_XBUTTONDOWN: case WM_XBUTTONUP: button(GET_XBUTTON_WPARAM(w) == XBUTTON1 ? 3 : 4, m == WM_XBUTTONDOWN, l); return TRUE;
    case WM_MOUSEWHEEL: if (hold && !page()) put((WinEvent){ .kind = WIN_WHEEL, .dy = GET_WHEEL_DELTA_WPARAM(w) }); return 0;
    case WM_MOUSEHWHEEL: if (hold && !page()) put((WinEvent){ .kind = WIN_WHEEL, .dx = GET_WHEEL_DELTA_WPARAM(w) }); return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); SetCursor(hold && pointer && under(p.x, p.y) == UI_VIDEO ? pointer : LoadCursorW(NULL, (LPCWSTR)IDC_ARROW)); return TRUE; } break;
    case WM_APP: { HCURSOR old = pointer; pointer = (HCURSOR)w; POINT p; GetCursorPos(&p); if (WindowFromPoint(p) == h && hold && !page()) SendMessageW(h, WM_SETCURSOR, (WPARAM)h, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE)); if (old) DestroyCursor(old); return 0; }
    case WM_APP + 1: fill(!full); return 0;
    case WM_APP + 2: if (!asleep) { asleep = 1; SetTimer(h, 1, 10, NULL); } return 0;
    case WM_APP + 3: if (w == 'F') fill(!full); else if (w == 'S') home(!look().home); else if (w == 'Q') PostMessageW(h, WM_CLOSE, 0, 0); else if (w == VK_ESCAPE) { if (look().home) home(0); } else if (w == VK_LEFT || w == VK_RIGHT) next_one((int)l); else by_number((int)l - 1); return 0;
    case WM_KILLFOCUS: let_go(); return 0;
    case WM_CAPTURECHANGED: if ((HWND)l != h && held) { held = 0; let_go(); } return 0;
    case WM_SIZE: if (w != SIZE_MINIMIZED) { width = max(1, LOWORD(l)); height = max(1, HIWORD(l)); resized = 1; EDIT(ui.zoomed = w == SIZE_MAXIMIZED); } return 0;
    case WM_TIMER:
        if (w == 1) { /* A still picture has to follow as well. Never waits for the other thread: that one may be waiting for this one. */ if (TryEnterCriticalSection(&gfx)) { KillTimer(h, 1); asleep = 0; draw(); LeaveCriticalSection(&gfx); } }
        else if (w == 3) { KillTimer(h, 3); if (full) EDIT(ui.bar = 1); } else if (w == 4) { KillTimer(h, 4); if (full) EDIT(ui.bar = 0); } else if (w == 5) put((WinEvent){ .kind = WIN_SHOTS });
        return 0;
    case WM_PAINT: ValidateRect(h, NULL); EDIT((void)0); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_CLOSE: let_go(); if (!full) { WINDOWPLACEMENT p = { sizeof p }; if (GetWindowPlacement(h, &p)) { RECT r = p.rcNormalPosition; WCHAR t[80]; swprintf(t, 80, L"%d,%d,%d,%d,%d", r.left, r.top, r.right, r.bottom, p.showCmd == SW_SHOWMAXIMIZED); keep_in_mind(L"place", t); } } EnterCriticalSection(&lock); closed = 1; LeaveCriticalSection(&lock); WakeAllConditionVariable(&some); ShowWindow(h, SW_HIDE); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static WCHAR first_title[200]; static int start_full, opened;
static int device(void);
static DWORD WINAPI ui_thread(void *x) {
    (void)x; SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); HINSTANCE me = GetModuleHandleW(NULL); HICON big = LoadIconW(me, MAKEINTRESOURCEW(1)); WNDCLASSW c = { .style = CS_HREDRAW | CS_VREDRAW, .lpfnWndProc = message, .hInstance = me, .hIcon = big, .lpszClassName = L"bloodsekai", .hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH) }; RegisterClassW(&c);
    // As large as three quarters of the screen the pointer is on, or where it was the last time (if that place still exists).
    POINT p; GetCursorPos(&p); MONITORINFO m = { sizeof m }; GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTOPRIMARY), &m); int mw = m.rcWork.right - m.rcWork.left, mh = m.rcWork.bottom - m.rcWork.top, w = mw * 3 / 4, h = min(mh * 9 / 10, w * 9 / 16 + 44), zoom = 0; RECT r = { m.rcWork.left + (mw - w) / 2, m.rcWork.top + (mh - h) / 2, 0, 0 }; r.right = r.left + w; r.bottom = r.top + h;
    WCHAR t[80]; RECT q; GetPrivateProfileStringW(L"bloodsekai", L"place", L"", t, 80, ini()); int z = 0; if (swscanf(t, L"%d,%d,%d,%d,%d", &q.left, &q.top, &q.right, &q.bottom, &z) == 5 && q.right - q.left > 300 && q.bottom - q.top > 200 && MonitorFromRect(&q, MONITOR_DEFAULTTONULL)) { r = q; zoom = z; }
    win = CreateWindowExW(0, L"bloodsekai", first_title, WS_OVERLAPPEDWINDOW, r.left, r.top, r.right - r.left, r.bottom - r.top, NULL, NULL, me, NULL);
    if (win) { BOOL yes = TRUE; COLORREF line = RGB(0x33, 0x36, 0x40); DwmSetWindowAttribute(win, 20, &yes, sizeof yes); DwmSetWindowAttribute(win, 34, &line, sizeof line); /* dark, and a quiet edge */ ui.scale = GetDpiForWindow(win) / 96.f; SetWindowPos(win, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED); RECT v; GetClientRect(win, &v); width = max(1, v.right); height = max(1, v.bottom); opened = device(); }
    if (opened) { if (getenv("BLOODSEKAI_LOG")) SetWindowPos(win, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); else { ShowWindow(win, zoom ? SW_SHOWMAXIMIZED : SW_SHOW); SetForegroundWindow(win); } if (start_full) fill(1); hook = SetWindowsHookExW(WH_KEYBOARD_LL, keys, me, 0); EDIT((void)0); } SetEvent(ready); if (!opened) return 0;
    for (MSG g; GetMessageW(&g, NULL, 0, 0) > 0;) { TranslateMessage(&g); DispatchMessageW(&g); } return 0;
}
static void wide_of(const uint8_t *t, size_t n, WCHAR *to, int room) { int k = MultiByteToWideChar(CP_UTF8, 0, (const char *)t, (int)min(n, (size_t)room - 1), to, room - 1); to[k] = 0; }
int32_t win_open(const uint8_t *title, size_t n, uint32_t fullscreen) {
    InitializeCriticalSection(&uil); InitializeCriticalSection(&lock); InitializeCriticalSection(&gfx); InitializeConditionVariable(&some);
    // Started a second time: the window that is there comes to the front.
    CreateMutexW(NULL, FALSE, L"bloodsekai-is-running"); if (GetLastError() == ERROR_ALREADY_EXISTS) { HWND old = FindWindowW(L"bloodsekai", NULL); if (old) { if (IsIconic(old)) ShowWindow(old, SW_RESTORE); SetForegroundWindow(old); } return -1; }
    ready = CreateEventW(NULL, TRUE, FALSE, NULL); wide_of(title, n, first_title, 200); start_full = fullscreen == 2 ? recall(L"full", 0) : (int)fullscreen; ui.mac_keys = recall(L"mac_keys", 0); ui.stats = recall(L"stats", 1); timeBeginPeriod(1);
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS); CreateThread(NULL, 0, ui_thread, NULL, 0, NULL); WaitForSingleObject(ready, INFINITE); if (!opened) MessageBoxW(NULL, L"Bloodsekai could not open its window on this graphics card.", L"Bloodsekai", MB_ICONERROR); return opened;
}
/// 0 looking for the Mac, 1 it is there, 2 something has to be done first.
void win_state(uint32_t link, const uint8_t *t, size_t n, const uint8_t *hint, size_t hn, const uint8_t *mac, size_t mn) {
    log_line("state %u: %.*s", link, (int)n, (const char *)t); if (link == 1) greeted = 0;
    EDIT(if (link != 1) { ui.n = 0; ui.current = 0; ui.home = 0; } else if (ui.link != 1) ui.current = 0; ui.link = (int)link; wide_of(t, n, ui.text, 160); wide_of(hint, hn, ui.hint, 260); wide_of(mac, mn, ui.mac, 80)); if (link != 1) PostMessageW(win, WM_APP, 0, 0);
}
void win_stats(uint32_t fps, uint32_t mbit) { log_line("%u fps  %u Mbit/s", fps, mbit); if (look().stats) EDIT(ui.fps = (int)fps; ui.mbit = (int)mbit); }
static UiScreen coming[UI_SCREENS];
void win_screen(uint32_t i, uint32_t id, uint32_t w, uint32_t h, uint32_t hz, uint32_t marks, const uint8_t *name, size_t n) { if (i >= UI_SCREENS) return; coming[i] = (UiScreen){ id, w, h, hz, marks }; wide_of(name, n, coming[i].name, 64); log_line("screen %u: %.*s %ux%u %u Hz, marks %u", id, (int)n, (const char *)name, w, h, hz, marks); }
/// The list is complete. The first one of a visit decides where one begins: the screen of the last time, or the overview if there was none.
void win_screens(uint32_t n) {
    n = min(n, UI_SCREENS); EDIT(memcpy(ui.list, coming, sizeof coming); ui.n = (int)n); if (greeted) return; greeted = 1; UiState s = look(); put((WinEvent){ .kind = WIN_KEYS, .a = !s.mac_keys }); WCHAR was[64]; GetPrivateProfileStringW(L"bloodsekai", L"screen", L"", was, 64, ini());
    for (uint32_t i = 0; i < n; i++) if (was[0] && !wcscmp(was, s.list[i].name)) { if (s.current ? s.list[i].id != s.current : !(s.list[i].marks & 1)) put((WinEvent){ .kind = WIN_CHOOSE, .a = s.list[i].id }); return; }
    if (n > 1) PostMessageW(win, WM_APP + 3, 'S', 0);
}
void win_shot(uint32_t id, uint32_t w, uint32_t h, const uint8_t *px, size_t n) { if (!w || !h || w > 2048 || h > 2048 || n != (size_t)w * h * 4) return; EnterCriticalSection(&gfx); ui_shot(id, w, h, px); LeaveCriticalSection(&gfx); EDIT((void)0); }
int32_t win_cursor(const uint8_t *p, size_t n, uint32_t w, uint32_t h, int32_t hx, int32_t hy) {
    if (!w || !h || w > 512 || h > 512 || n != (size_t)w * h * 4) return 0; RECT r = place(); float k = (float)(r.right - r.left) / vw; int W = max(1, (int)(w * k + .5f)), H = max(1, (int)(h * k + .5f)); if (W > 512 || H > 512) return 0;
    BITMAPINFO b = { .bmiHeader = { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB } }; void *bits = NULL; HBITMAP color = CreateDIBSection(NULL, &b, DIB_RGB_COLORS, &bits, NULL, 0); if (!color) return 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {   // the Mac's colours are already multiplied by how solid they are, Windows wants them plain; and in the size of the picture here (mean of what falls into a pixel)
        int x0 = (int)(x / k), y0 = (int)(y / k), x1 = min((int)w, max(x0 + 1, (int)((x + 1) / k))), y1 = min((int)h, max(y0 + 1, (int)((y + 1) / k))); unsigned s[4] = { 0 }, c = 0; for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++, c++) for (int q = 0; q < 4; q++) s[q] += p[(j * w + i) * 4 + q];
        BYTE *o = (BYTE *)bits + (y * W + x) * 4; unsigned a = s[3]; o[3] = (BYTE)(c ? a / c : 0); for (int q = 0; q < 3; q++) o[2 - q] = (BYTE)(a ? min(255, s[q] * 255 / a) : 0); }
    size_t row = (size_t)((W + 15) / 16) * 2; BYTE *zero = calloc(row, H); HBITMAP mask = CreateBitmap(W, H, 1, 1, zero); free(zero); ICONINFO i = { FALSE, (DWORD)min(W - 1, max(0, (int)(hx * k))), (DWORD)min(H - 1, max(0, (int)(hy * k))), mask, color }; HICON icon = CreateIconIndirect(&i); DeleteObject(color); DeleteObject(mask);
    if (!icon) return 0; PostMessageW(win, WM_APP, (WPARAM)icon, 0); return 1;
}

// ---- the graphics card (always inside `gfx`)
static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static IDXGISwapChain1 *chain; static ID3D11RenderTargetView *target; static ID3D11VertexShader *vs; static ID3D11PixelShader *ps; static ID3D11SamplerState *smooth; static ID3D11Buffer *uni; static int tearing;
static ID3D11Texture2D *mine; static ID3D11ShaderResourceView *luma, *chroma; static UINT mw, mh; static int have;
static const char SHADER[] =
    "cbuffer C : register(b0) { float2 part; float2 size; };"
    "struct V { float4 p : SV_Position; float2 t : TEXCOORD0; };"
    "V v(uint i : SV_VertexID) { V o; float2 t = float2(i & 1, i >> 1); o.p = float4(t.x * 2 - 1, 1 - t.y * 2, 0, 1); o.t = t * part; return o; }"
    "Texture2D<float> Y : register(t0); Texture2D<float2> C2 : register(t1); SamplerState s : register(s0);"
    // BT.709, 16 to 235. (The half pixel the colours lie to the left is made up for.)
    "float4 p(V i) : SV_Target { float y = (Y.Sample(s, i.t) * 255 - 16) / 219; float2 c = (C2.Sample(s, i.t + float2(.5 / size.x, 0)) * 255 - 128) / 224;"
    " return float4(saturate(float3(y + 1.5748 * c.y, y - 0.1873 * c.x - 0.4681 * c.y, y + 1.8556 * c.x)), 1); }";
static int device(void) {
    IDXGIFactory2 *f = NULL; IDXGIFactory5 *f5 = NULL; if (FAILED(CreateDXGIFactory2(0, &IID_IDXGIFactory2, (void **)&f))) return 0; BOOL ok = FALSE; if (SUCCEEDED(IDXGIFactory2_QueryInterface(f, &IID_IDXGIFactory5, (void **)&f5))) { IDXGIFactory5_CheckFeatureSupport(f5, DXGI_FEATURE_PRESENT_ALLOW_TEARING, &ok, sizeof ok); DROP(f5); } tearing = ok;
    // The card whose screen the window is on: pictures would have to travel between cards otherwise.
    HMONITOR on = MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST); IDXGIAdapter1 *a = NULL, *use = NULL; for (UINT i = 0; !use && IDXGIFactory2_EnumAdapters1(f, i, &a) == S_OK; i++) { IDXGIOutput *o; for (UINT j = 0; IDXGIAdapter1_EnumOutputs(a, j, &o) == S_OK; j++) { DXGI_OUTPUT_DESC d; if (SUCCEEDED(IDXGIOutput_GetDesc(o, &d)) && d.Monitor == on) use = a; DROP(o); } if (!use) DROP(a); }
    D3D_FEATURE_LEVEL l[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 }; HRESULT r = D3D11CreateDevice((IDXGIAdapter *)use, use ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_VIDEO_SUPPORT | D3D11_CREATE_DEVICE_BGRA_SUPPORT, l, 2, D3D11_SDK_VERSION, &dev, NULL, &ctx); DROP(use); if (FAILED(r)) { DROP(f); return 0; }
    ID3D11Multithread *mt; if (SUCCEEDED(ID3D11Device_QueryInterface(dev, &IID_ID3D11Multithread, (void **)&mt))) { ID3D11Multithread_SetMultithreadProtected(mt, TRUE); DROP(mt); } IDXGIDevice1 *g; if (SUCCEEDED(ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice1, (void **)&g))) { IDXGIDevice1_SetMaximumFrameLatency(g, 1); DROP(g); }
    DXGI_SWAP_CHAIN_DESC1 d = { .Width = width, .Height = height, .Format = DXGI_FORMAT_B8G8R8A8_UNORM, .SampleDesc = { 1, 0 }, .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, .BufferCount = 3, .SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD, .Flags = tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0 };
    r = IDXGIFactory2_CreateSwapChainForHwnd(f, (IUnknown *)dev, win, &d, NULL, NULL, &chain); if (SUCCEEDED(r)) IDXGIFactory2_MakeWindowAssociation(f, win, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES); DROP(f); if (FAILED(r)) return 0;
    ID3DBlob *b = NULL, *e = NULL; if (FAILED(D3DCompile(SHADER, sizeof SHADER - 1, NULL, NULL, NULL, "v", "vs_5_0", 0, 0, &b, &e))) return 0; ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &vs); DROP(b); if (FAILED(D3DCompile(SHADER, sizeof SHADER - 1, NULL, NULL, NULL, "p", "ps_5_0", 0, 0, &b, &e))) return 0; ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &ps); DROP(b);
    D3D11_SAMPLER_DESC s = { .Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR, .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP, .MaxLOD = D3D11_FLOAT32_MAX }; ID3D11Device_CreateSamplerState(dev, &s, &smooth); D3D11_BUFFER_DESC u = { .ByteWidth = 16, .Usage = D3D11_USAGE_DEFAULT, .BindFlags = D3D11_BIND_CONSTANT_BUFFER }; ID3D11Device_CreateBuffer(dev, &u, NULL, &uni);
    return vs && ps && smooth && uni && ui_start(dev);
}
static int draw(void) {
    if (!chain) return 0; UINT flags = tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    if (resized || !target) { resized = 0; ui_lost(); DROP(target); ID3D11DeviceContext_OMSetRenderTargets(ctx, 0, NULL, NULL); IDXGISwapChain1_ResizeBuffers(chain, 0, width, height, DXGI_FORMAT_UNKNOWN, flags); ID3D11Texture2D *t = NULL; if (FAILED(IDXGISwapChain1_GetBuffer(chain, 0, &IID_ID3D11Texture2D, (void **)&t))) return 0; ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)t, NULL, &target); DROP(t); if (!target) return 0; ui_bind(chain); }
    float black[4] = { 0, 0, 0, 1 }; ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &target, NULL); ID3D11DeviceContext_ClearRenderTargetView(ctx, target, black);
    if (have && look().link == 1) {
        RECT r = place(); D3D11_VIEWPORT v = { (float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top), 0, 1 }; float c[4] = { (float)vw / mw, (float)vh / mh, (float)mw, (float)mh }; ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)uni, 0, NULL, c, 0, 0); ID3D11ShaderResourceView *in[2] = { luma, chroma };
        ID3D11DeviceContext_RSSetViewports(ctx, 1, &v); ID3D11DeviceContext_IASetInputLayout(ctx, NULL); ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); ID3D11DeviceContext_VSSetShader(ctx, vs, NULL, 0); ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &uni); ID3D11DeviceContext_PSSetShader(ctx, ps, NULL, 0); ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &uni); ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, in); ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &smooth); ID3D11DeviceContext_Draw(ctx, 4, 0);
        ID3D11ShaderResourceView *none[2] = { NULL, NULL }; ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, none);
    }
    UiState s = look(); int moves = ui_draw(&s, width, height); IDXGISwapChain1_Present(chain, 0, tearing ? DXGI_PRESENT_ALLOW_TEARING : 0); if (moves) PostMessageW(win, WM_APP + 2, 0, 0); return moves;
}

// ---- the decoder
static IMFTransform *mft; static IMFActivate *made; static IMFDXGIDeviceManager *manager; static LONGLONG stamp; static int rate = 240;
static void no_decoder(void) { if (mft) { IMFTransform_ProcessMessage(mft, MFT_MESSAGE_NOTIFY_END_STREAMING, 0); IMFTransform_ProcessMessage(mft, MFT_MESSAGE_SET_D3D_MANAGER, 0); } DROP(mft); if (made) IMFActivate_ShutdownObject(made); DROP(made); }
static int nv12(void) { for (DWORD i = 0;; i++) { IMFMediaType *t; GUID g; if (FAILED(IMFTransform_GetOutputAvailableType(mft, 0, i, &t))) return 0; int ok = SUCCEEDED(IMFMediaType_GetGUID(t, &MF_MT_SUBTYPE, &g)) && IsEqualGUID(&g, &MFVideoFormat_NV12) && SUCCEEDED(IMFTransform_SetOutputType(mft, 0, t, 0)); DROP(t); if (ok) return 1; } }
static int decoder(IMFActivate *a) {
    made = a; IMFActivate_AddRef(a); if (FAILED(IMFActivate_ActivateObject(a, &IID_IMFTransform, (void **)&mft))) return 0; IMFAttributes *q; UINT32 aware = 0; if (FAILED(IMFTransform_GetAttributes(mft, &q))) return 0; IMFAttributes_GetUINT32(q, &MF_SA_D3D11_AWARE, &aware); IMFAttributes_SetUINT32(q, &MF_LOW_LATENCY, 1); DROP(q); if (!aware) return 0;
    if (FAILED(IMFTransform_ProcessMessage(mft, MFT_MESSAGE_SET_D3D_MANAGER, (ULONG_PTR)manager))) return 0; IMFMediaType *t; if (FAILED(MFCreateMediaType(&t))) return 0; IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFVideoFormat_HEVC); IMFMediaType_SetUINT64(t, &MF_MT_FRAME_SIZE, (UINT64)vw << 32 | (UINT32)vh); IMFMediaType_SetUINT64(t, &MF_MT_FRAME_RATE, (UINT64)rate << 32 | 1); IMFMediaType_SetUINT32(t, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    HRESULT r = IMFTransform_SetInputType(mft, 0, t, 0); DROP(t); MFT_OUTPUT_STREAM_INFO s; if (FAILED(r) || !nv12() || FAILED(IMFTransform_GetOutputStreamInfo(mft, 0, &s)) || !(s.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES))) return 0;
    IMFTransform_ProcessMessage(mft, MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0); IMFTransform_ProcessMessage(mft, MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0); return 1;
}
/// Pictures of this screen come next.
int32_t win_video(uint32_t wide, uint32_t high, uint32_t hz, uint32_t id) {
    log_line("now screen %u: %ux%u", id, wide, high); EDIT(ui.current = id; if (ui.hover >= UI_TAB) ui.hover = 0;);
    if (wide < 64 || high < 64 || wide > 8192 || high > 8192) return 0; CoInitializeEx(NULL, COINIT_MULTITHREADED); EnterCriticalSection(&gfx); int ok = 0; static int begun; if (!begun) { UINT token; if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE)) || FAILED(MFCreateDXGIDeviceManager(&token, &manager)) || FAILED(IMFDXGIDeviceManager_ResetDevice(manager, (IUnknown *)dev, token))) goto out; begun = 1; }
    no_decoder(); vw = wide; vh = high; rate = hz ? hz : 240; have = 0; stamp = 0; MFT_REGISTER_TYPE_INFO in = { MFMediaType_Video, MFVideoFormat_HEVC }; IMFActivate **all = NULL; UINT32 n = 0; if (FAILED(MFTEnumEx(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, &in, NULL, &all, &n))) goto out;
    for (UINT32 i = 0; i < n; i++) { UINT32 async = 0; IMFActivate_GetUINT32(all[i], &MF_TRANSFORM_ASYNC, &async); if (!ok && !async) { ok = decoder(all[i]); if (!ok) no_decoder(); } DROP(all[i]); } CoTaskMemFree(all);
out: LeaveCriticalSection(&gfx); return ok;
}
/// Takes the picture out of the decoder's own memory, so that the decoder can go on with it.
static int keep(IMFSample *s) {
    IMFMediaBuffer *b = NULL; IMFDXGIBuffer *g = NULL; ID3D11Texture2D *t = NULL; UINT i = 0; int ok = 0; if (SUCCEEDED(IMFSample_GetBufferByIndex(s, 0, &b)) && SUCCEEDED(IMFMediaBuffer_QueryInterface(b, &IID_IMFDXGIBuffer, (void **)&g)) && SUCCEEDED(IMFDXGIBuffer_GetResource(g, &IID_ID3D11Texture2D, (void **)&t)) && SUCCEEDED(IMFDXGIBuffer_GetSubresourceIndex(g, &i))) {
        D3D11_TEXTURE2D_DESC d; ID3D11Texture2D_GetDesc(t, &d);
        if (!mine || d.Width != mw || d.Height != mh) { DROP(luma); DROP(chroma); DROP(mine); mw = d.Width; mh = d.Height; d.ArraySize = d.MipLevels = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = d.MiscFlags = 0; D3D11_SHADER_RESOURCE_VIEW_DESC v = { .Format = DXGI_FORMAT_R8_UNORM, .ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D }; v.Texture2D.MipLevels = 1;
            if (SUCCEEDED(ID3D11Device_CreateTexture2D(dev, &d, NULL, &mine))) { ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)mine, &v, &luma); v.Format = DXGI_FORMAT_R8G8_UNORM; ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)mine, &v, &chroma); } }
        if (mine && luma && chroma) { ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)mine, 0, 0, 0, 0, (ID3D11Resource *)t, i, NULL); have = ok = 1; }
    } DROP(t); DROP(g); DROP(b); return ok;
}
/// Everything the decoder has ready. -1 if it is broken.
static int empty(void) {
    int got = 0; for (int changes = 0;;) { MFT_OUTPUT_DATA_BUFFER o = { 0 }; DWORD st = 0; HRESULT r = IMFTransform_ProcessOutput(mft, 0, 1, &o, &st); DROP(o.pEvents); if (r == MF_E_TRANSFORM_NEED_MORE_INPUT) { DROP(o.pSample); return got; } if (r == MF_E_TRANSFORM_STREAM_CHANGE) { DROP(o.pSample); if (++changes > 4 || !nv12()) return -1; continue; } if (FAILED(r)) { DROP(o.pSample); return -1; } if (o.pSample) { got |= keep(o.pSample); DROP(o.pSample); } }
}
int32_t win_show(const uint8_t *data, size_t n, uint32_t key, uint32_t seq) {
    EnterCriticalSection(&gfx); int r = -1; IMFMediaBuffer *b = NULL; IMFSample *s = NULL; BYTE *p; if (!mft || FAILED(MFCreateMemoryBuffer((DWORD)n, &b)) || FAILED(IMFMediaBuffer_Lock(b, &p, NULL, NULL))) goto out; memcpy(p, data, n); IMFMediaBuffer_Unlock(b); IMFMediaBuffer_SetCurrentLength(b, (DWORD)n); if (FAILED(MFCreateSample(&s))) goto out;
    LONGLONG step = 10000000 / rate; IMFSample_AddBuffer(s, b); IMFSample_SetSampleTime(s, stamp); IMFSample_SetSampleDuration(s, step); stamp += step; if (key) IMFSample_SetUINT32(s, &MFSampleExtension_CleanPoint, 1);
    HRESULT h = IMFTransform_ProcessInput(mft, 0, s, 0); int early = 0; if (h == MF_E_NOTACCEPTING) { early = empty(); if (early < 0) goto out; h = IMFTransform_ProcessInput(mft, 0, s, 0); } if (FAILED(h)) goto out; r = empty(); if (r >= 0) r |= early; if (r > 0) draw();
out: DROP(s); DROP(b); LeaveCriticalSection(&gfx); put((WinEvent){ .kind = WIN_ACK, .a = seq }); return r;
}
