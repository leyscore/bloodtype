#define COBJMACROS
// Windows: a hook on the keyboard, the notification area, a layered window, and typed input.
#include "reach.h"
#include <windows.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <oleacc.h>
#include <uiautomationclient.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define TRAY_MSG (WM_APP + 1)
#define ICON_MSG (WM_APP + 2)
#define FLOAT_MSG (WM_APP + 3)
#define CALL_MSG (WM_APP + 4)
#define MOST 64u
// Marks what we type, so that our own hook lets it by.
#define OURS ((ULONG_PTR)0x44494354)

typedef struct { uint32_t what; uint64_t at; } Event;

static struct {
    SRWLOCK lock;
    CONDITION_VARIABLE came;
    Event ring[MOST];
    uint32_t from, count;
    HANDLE thread, ready;
    HWND window, bubble;
    HHOOK hook;
    HICON icon;
    UINT bar_made;
    // The keys to hold, both 0 to be told all of them; which are down, and which presses were kept from the apps.
    uint32_t a, b;
    bool down[256], eaten[256];
    bool held, running, bar, shown, touched;
    // What floats, waiting for the thread of the window to show it.
    HBITMAP picture;
    SIZE size;
    bool touch, quick, aimed;
    int right, up;
    // The cursor of the app in front, on the screen.
    POINT aim;
    LONG aims;
    // When the person typed last; 0: not yet.
    volatile ULONGLONG typed;
    wchar_t lines[1024];
} R = { .lock = SRWLOCK_INIT, .came = CONDITION_VARIABLE_INIT };

static void say(uint32_t what) {
    AcquireSRWLockExclusive(&R.lock);
    if (R.count < MOST) R.ring[(R.from + R.count++) % MOST] = (Event){ what, GetTickCount64() };
    ReleaseSRWLockExclusive(&R.lock);
    WakeConditionVariable(&R.came);
}

// USB numbers of the keys, by their place on the keyboard: `scan`, plus 0x100 for those the PC's keyboards added later.
static const struct { uint16_t scan; uint8_t key; } places[] = {
    { 0x01, 41 }, { 0x02, 30 }, { 0x03, 31 }, { 0x04, 32 }, { 0x05, 33 }, { 0x06, 34 }, { 0x07, 35 }, { 0x08, 36 }, { 0x09, 37 }, { 0x0a, 38 }, { 0x0b, 39 },
    { 0x0c, 45 }, { 0x0d, 46 }, { 0x0e, 42 }, { 0x0f, 43 }, { 0x10, 20 }, { 0x11, 26 }, { 0x12, 8 }, { 0x13, 21 }, { 0x14, 23 }, { 0x15, 28 }, { 0x16, 24 },
    { 0x17, 12 }, { 0x18, 18 }, { 0x19, 19 }, { 0x1a, 47 }, { 0x1b, 48 }, { 0x1c, 40 }, { 0x1d, 224 }, { 0x1e, 4 }, { 0x1f, 22 }, { 0x20, 7 }, { 0x21, 9 },
    { 0x22, 10 }, { 0x23, 11 }, { 0x24, 13 }, { 0x25, 14 }, { 0x26, 15 }, { 0x27, 51 }, { 0x28, 52 }, { 0x29, 53 }, { 0x2a, 225 }, { 0x2b, 49 }, { 0x2c, 29 },
    { 0x2d, 27 }, { 0x2e, 6 }, { 0x2f, 25 }, { 0x30, 5 }, { 0x31, 17 }, { 0x32, 16 }, { 0x33, 54 }, { 0x34, 55 }, { 0x35, 56 }, { 0x36, 229 }, { 0x136, 229 },
    { 0x38, 226 }, { 0x39, 44 }, { 0x3a, 57 }, { 0x3b, 58 }, { 0x3c, 59 }, { 0x3d, 60 }, { 0x3e, 61 }, { 0x3f, 62 }, { 0x40, 63 }, { 0x41, 64 }, { 0x42, 65 },
    { 0x43, 66 }, { 0x44, 67 }, { 0x57, 68 }, { 0x58, 69 }, { 0x56, 100 }, { 0x11d, 228 }, { 0x138, 230 }, { 0x15b, 227 }, { 0x15c, 231 }, { 0x15d, 101 },
};
enum { PLACES = sizeof places / sizeof *places };
static uint32_t key_of(const KBDLLHOOKSTRUCT *k) {
    // Some keyboards and tools send a key without its place.
    static const struct { uint8_t vk, key; } plain[] = { { VK_RCONTROL, 228 }, { VK_LCONTROL, 224 }, { VK_RMENU, 230 }, { VK_LMENU, 226 }, { VK_RSHIFT, 229 }, { VK_LSHIFT, 225 }, { VK_LWIN, 227 }, { VK_RWIN, 231 } };
    for (size_t i = 0; i < sizeof plain / sizeof *plain; i++) if (k->vkCode == plain[i].vk) return plain[i].key;
    uint32_t scan = (k->scanCode & 0xff) | (k->flags & LLKHF_EXTENDED ? 0x100 : 0);
    for (int i = 0; i < PLACES; i++) if (places[i].scan == scan) return places[i].key;
    return 0;
}
static int vk_of(uint32_t key) {
    switch (key) { case 228: return VK_RCONTROL; case 224: return VK_LCONTROL; case 230: return VK_RMENU; case 226: return VK_LMENU; case 229: return VK_RSHIFT; case 225: return VK_LSHIFT; case 227: return VK_LWIN; case 231: return VK_RWIN; }
    for (int i = 0; i < PLACES; i++) if (places[i].key == key) return (int)MapVirtualKeyW(places[i].scan, MAPVK_VSC_TO_VK_EX);
    return 0;
}
static bool modifier(uint32_t key) { return key >= 224 && key <= 231; }
// In a pair, a left key and a right one are the same: nobody looks for which Ctrl it was.
static bool is_down(uint32_t key) { return R.down[key] || (R.b && modifier(key) && R.down[key ^ 4]); }
static bool ours(uint32_t key) { return key && (key == R.a || key == R.b || (R.b && modifier(key) && ((key ^ 4) == R.a || (key ^ 4) == R.b))); }

static bool in_front(void) {
    DWORD id = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &id);
    return id == GetCurrentProcessId();
}

static INPUT key(WORD vk, WORD unit, DWORD how) { return (INPUT){ .type = INPUT_KEYBOARD, .ki = { .wVk = vk, .wScan = unit, .dwFlags = how, .dwExtraInfo = OURS } }; }
// Alt or Win pressed alone opens a menu as it is let go, unless something came between: a key that means nothing.
static void hush(void) { INPUT in[2] = { key(0xe8, 0, 0), key(0xe8, 0, KEYEVENTF_KEYUP) }; SendInput(2, in, sizeof *in); }

// Windows drops a hook that is slow to answer: this one only notes. True: the apps are not told.
static bool heard(uint32_t k, bool down) {
    if (down && !ours(k)) R.typed = GetTickCount64();
    if (!k) { R.touched |= down; if (down && R.held) say(REACH_OTHER); return false; }
    bool again = down && R.down[k];
    R.down[k] = down;
    if (!R.a) {
        if (!in_front()) return false;
        if (!again) say((down ? REACH_KEY_DOWN : REACH_KEY_UP) | k << 8);
        // Tab, Enter and Escape still work the window; Win would leave it, F10 and Alt open a menu.
        return modifier(k) || (k >= 58 && k <= 69) || k == 101;
    }
    if (ours(k)) {
        bool all = is_down(R.a) && (!R.b || is_down(R.b));
        if (all != R.held) { R.held = all; say(all ? REACH_DOWN : REACH_UP); if (all && ((R.a & 0xfe) != 228 || R.b)) hush(); }
        if (modifier(k)) return false;
        // F1 would open its help, the space of Ctrl and Space would be typed.
        if (down && !again) R.eaten[k] = all;
        bool eat = R.eaten[k];
        if (!down) R.eaten[k] = false;
        return eat;
    }
    // Escape while the key is held is for us alone: Ctrl and Escape would open the Start menu.
    if (k == 41 && down && !again) R.eaten[k] = R.held;
    if (k == 41 && R.eaten[k]) { if (!down) R.eaten[k] = false; else if (!again) say(REACH_ESCAPE); return true; }
    if (!down) return false;
    R.touched = true;
    if (k == 41) say(REACH_ESCAPE); else if (R.held) say(REACH_OTHER);
    return false;
}
static LRESULT CALLBACK on_key(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
        // 0x21d: the Ctrl that Windows makes up beside AltGr.
        if (k->dwExtraInfo != OURS && k->scanCode != 0x21d && heard(key_of(k), wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) return 1;
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

// A picture for Windows: BGRA, multiplied by its alpha.
static HBITMAP picture_of(const uint8_t *rgba, int w, int h) {
    BITMAPINFO i = { .bmiHeader = { .biSize = sizeof(BITMAPINFOHEADER), .biWidth = w, .biHeight = -h, .biPlanes = 1, .biBitCount = 32 } };
    uint8_t *px = NULL;
    HBITMAP b = CreateDIBSection(NULL, &i, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    if (!b || !px) return NULL;
    for (size_t k = 0; k < (size_t)w * (size_t)h * 4; k += 4) { px[k] = rgba[k + 2]; px[k + 1] = rgba[k + 1]; px[k + 2] = rgba[k]; px[k + 3] = rgba[k + 3]; }
    return b;
}

static void show_icon(DWORD how) {
    if (!R.bar || !R.icon) return;
    NOTIFYICONDATAW n = { .cbSize = sizeof n, .hWnd = R.window, .uID = 1, .uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP, .uCallbackMessage = TRAY_MSG, .hIcon = R.icon };
    // The first line of the menu is the name of the app.
    AcquireSRWLockShared(&R.lock);
    size_t to = 0;
    while (to < 127 && R.lines[to] && R.lines[to] != L'\n') { n.szTip[to] = R.lines[to]; to++; }
    ReleaseSRWLockShared(&R.lock);
    if (Shell_NotifyIconW(how, &n) && how == NIM_ADD) R.shown = true;
}

static void show_menu(HWND w) {
    HMENU menu = CreatePopupMenu();
    wchar_t lines[1024];
    AcquireSRWLockShared(&R.lock);
    memcpy(lines, R.lines, sizeof lines);
    ReleaseSRWLockShared(&R.lock);
    UINT n = 0;
    for (wchar_t *at = lines; *at; n++) {
        wchar_t *end = wcschr(at, L'\n');
        if (end) *end = 0;
        if (n) {
            if (!*at) AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
            else AppendMenuW(menu, MF_STRING | (*at == L'-' ? MF_GRAYED : 0), n, *at == L'-' ? at + 1 : at);
        }
        if (!end) break;
        at = end + 1;
    }
    POINT p;
    GetCursorPos(&p);
    // Without this, a click elsewhere does not close the menu.
    SetForegroundWindow(w);
    int got = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, p.x, p.y, 0, w, NULL);
    PostMessageW(w, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (got) say(REACH_MENU | (uint32_t)got << 8);
}

static HMONITOR screen(void) { HWND w = GetForegroundWindow(); return MonitorFromWindow(w ? w : R.window, MONITOR_DEFAULTTOPRIMARY); }

static void show_picture(void) {
    AcquireSRWLockExclusive(&R.lock);
    HBITMAP b = R.picture;
    SIZE size = R.size;
    bool touch = R.touch;
    int right = R.right, up = R.up;
    R.picture = NULL;
    ReleaseSRWLockExclusive(&R.lock);
    // What moves waits for less than the 16 ms of the clock.
    bool quick = b || size.cx;
    if (quick != R.quick) { R.quick = quick; if (quick) timeBeginPeriod(4); else timeEndPeriod(4); }
    if (!b) { if (!size.cx) ShowWindow(R.bubble, SW_HIDE); return; }
    MONITORINFO m = { .cbSize = sizeof m };
    GetMonitorInfoW(screen(), &m);
    // On the edge of the bar, or of the screen in a full-screen app.
    POINT to = { (m.rcWork.left + m.rcWork.right - size.cx) / 2 + right, m.rcWork.bottom - size.cy - up }, from = { 0, 0 };
    LONG_PTR style = GetWindowLongPtrW(R.bubble, GWL_EXSTYLE), want = touch ? style & ~WS_EX_TRANSPARENT : style | WS_EX_TRANSPARENT;
    if (want != style) SetWindowLongPtrW(R.bubble, GWL_EXSTYLE, want);
    HDC dc = CreateCompatibleDC(NULL);
    HGDIOBJ old = SelectObject(dc, b);
    BLENDFUNCTION how = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(R.bubble, NULL, &to, &size, dc, &from, 0, &how, ULW_ALPHA);
    SelectObject(dc, old);
    DeleteDC(dc);
    DeleteObject(b);
    if (!IsWindowVisible(R.bubble)) SetWindowPos(R.bubble, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

// A key to hold that is down and that the hook was not told of: Windows does not wait for a hook that is late, after a long
// rest for example, and takes it away in the end. It is told now, and the hook is set again.
static void missed(void) {
    for (int i = 0; i < 2; i++) {
        uint32_t k = i ? R.b : R.a;
        int vk = k && k < 232 && !R.down[k] ? vk_of(k) : 0;
        // AltGr makes up a Ctrl.
        if (!vk || !(GetAsyncKeyState(vk) & 0x8000) || (k == 224 && GetAsyncKeyState(VK_RMENU) & 0x8000)) continue;
        UnhookWindowsHookEx(R.hook);
        R.hook = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, GetModuleHandleW(NULL), 0);
        heard(k, true);
    }
}

static LRESULT CALLBACK on_message(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (w == R.bubble && w) {
        if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (m == WM_LBUTTONUP) { say(REACH_CLICK | (uint32_t)(LOWORD(lp) & 0xffff) << 8); return 0; }
        return DefWindowProcW(w, m, wp, lp);
    }
    if (m == TRAY_MSG) {
        if (LOWORD(lp) == WM_LBUTTONUP) say(REACH_MENU | 1u << 8);
        if (LOWORD(lp) == WM_RBUTTONUP) show_menu(w);
        return 0;
    }
    if (m == ICON_MSG) { HICON old = R.icon; R.icon = (HICON)lp; show_icon(R.shown ? NIM_MODIFY : NIM_ADD); if (old) DestroyIcon(old); return 0; }
    if (m == FLOAT_MSG) { show_picture(); return 0; }
    if (m == CALL_MSG) { say(REACH_CALLED); return 0; }
    // The bar was made again, after it crashed.
    if (R.bar_made && m == R.bar_made) { R.shown = false; show_icon(NIM_ADD); return 0; }
    // A key let go while Windows asked for a password is not told to hooks.
    if (m == WM_TIMER) {
        for (uint32_t k = 1; k < 256; k++) if (R.down[k] && !R.eaten[k]) { int vk = vk_of(k); if (vk && !(GetAsyncKeyState(vk) & 0x8000)) heard(k, false); }
        missed();
        return 0;
    }
    if (m == WM_CLOSE) { DestroyWindow(w); return 0; }
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}

static DWORD WINAPI run(void *unused) {
    (void)unused;
    // Pictures are given in the screen's own pixels.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // The hook answers before anything else that this computer does.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    HINSTANCE me = GetModuleHandleW(NULL);
    WNDCLASSW c = { .lpfnWndProc = on_message, .hInstance = me, .lpszClassName = R.bar ? L"DictationReach" : L"DictationKeys", .hCursor = LoadCursorW(NULL, IDC_ARROW) };
    RegisterClassW(&c);
    R.bar_made = RegisterWindowMessageW(L"TaskbarCreated");
    // Not a message-only window: those are not told that the bar was made again.
    R.window = CreateWindowExW(WS_EX_TOOLWINDOW, c.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, me, NULL);
    if (R.bar) R.bubble = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, c.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, me, NULL);
    R.hook = R.window ? SetWindowsHookExW(WH_KEYBOARD_LL, on_key, me, 0) : NULL;
    R.running = R.hook != NULL;
    if (R.running) SetTimer(R.window, 1, 250, NULL);
    SetEvent(R.ready);
    if (!R.running) return 1;
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    UnhookWindowsHookEx(R.hook);
    return 0;
}

int32_t dictation_reach_start(uint32_t bar) {
    if (R.running) return REACH_DONE;
    R.bar = bar != 0;
    if (R.bar) {
        // One at a time: a second one wakes the first, and leaves.
        CreateMutexW(NULL, FALSE, L"Local\\DictationReach");
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            HWND first = FindWindowW(L"DictationReach", NULL);
            DWORD id = 0;
            if (first) { GetWindowThreadProcessId(first, &id); AllowSetForegroundWindow(id); PostMessageW(first, CALL_MSG, 0, 0); }
            return REACH_ALREADY;
        }
    }
    R.ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    R.thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
    if (!R.thread) return REACH_FAILED;
    WaitForSingleObject(R.ready, INFINITE);
    CloseHandle(R.ready);
    return R.running ? REACH_DONE : REACH_FAILED;
}

void dictation_reach_stop(void) {
    if (!R.running) return;
    if (R.bar) {
        NOTIFYICONDATAW n = { .cbSize = sizeof n, .hWnd = R.window, .uID = 1 };
        Shell_NotifyIconW(NIM_DELETE, &n);
    }
    PostMessageW(R.window, WM_CLOSE, 0, 0);
    WaitForSingleObject(R.thread, 2000);
    CloseHandle(R.thread);
    R.running = false;
}

void dictation_reach_keys(uint32_t a, uint32_t b) { R.held = false; R.b = b & 0xff; R.a = a & 0xff; }

uint32_t dictation_reach_next(uint32_t ms, uint64_t *at) {
    uint32_t what = 0;
    AcquireSRWLockExclusive(&R.lock);
    if (R.count == 0) SleepConditionVariableSRW(&R.came, &R.lock, ms, 0);
    *at = GetTickCount64();
    if (R.count) { what = R.ring[R.from].what; *at = R.ring[R.from].at; R.from = (R.from + 1) % MOST; R.count--; }
    ReleaseSRWLockExclusive(&R.lock);
    return what;
}

uint32_t dictation_reach_icon_side(void) { return (uint32_t)GetSystemMetrics(SM_CXSMICON); }

void dictation_reach_icon(const uint8_t *rgba, uint64_t len, uint32_t side) {
    if (!R.window || side == 0 || side > 256 || len < (uint64_t)side * side * 4) return;
    HBITMAP colour = picture_of(rgba, (int)side, (int)side), mask = CreateBitmap((int)side, (int)side, 1, 1, NULL);
    ICONINFO info = { .fIcon = TRUE, .hbmMask = mask, .hbmColor = colour };
    HICON icon = CreateIconIndirect(&info);
    DeleteObject(mask);
    DeleteObject(colour);
    if (icon) PostMessageW(R.window, ICON_MSG, 0, (LPARAM)icon);
}

void dictation_reach_menu(const uint8_t *lines, uint64_t len) {
    AcquireSRWLockExclusive(&R.lock);
    int got = len > 0 && len < 4096 ? MultiByteToWideChar(CP_UTF8, 0, (const char *)lines, (int)len, R.lines, 1023) : 0;
    R.lines[got > 0 ? got : 0] = 0;
    ReleaseSRWLockExclusive(&R.lock);
}

uint32_t dictation_reach_scale(void) {
    HWND w = GetForegroundWindow();
    UINT dpi = w ? GetDpiForWindow(w) : 0;
    // An app that does not know about scales answers 96: the screen knows better.
    HDC dc = GetDC(NULL);
    UINT of = (UINT)GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    if (dpi < of) dpi = of;
    return dpi ? dpi * 1000 / 96 : 1000;
}

void dictation_reach_float(const uint8_t *rgba, uint64_t len, uint32_t w, uint32_t h, uint32_t touch, int32_t x, int32_t up) {
    if (!R.bubble || (uint64_t)w * h * 4 > len) return;
    HBITMAP b = w && h ? picture_of(rgba, (int)w, (int)h) : NULL;
    AcquireSRWLockExclusive(&R.lock);
    HBITMAP old = R.picture;
    R.picture = b;
    R.size = (SIZE){ (LONG)w, (LONG)h };
    R.right = x;
    R.up = up;
    R.touch = touch != 0;
    ReleaseSRWLockExclusive(&R.lock);
    // One that was not shown yet is late: its message shows this one.
    if (old) DeleteObject(old); else PostMessageW(R.window, FLOAT_MSG, 0, 0);
}

static bool told(double x, double y, double w, double h, POINT *to) {
    if (h <= 0 || (x == 0 && y == 0)) return false;
    *to = (POINT){ (LONG)(x + (w > 0 && w < 4 ? w / 2 : 0)), (LONG)(y + h / 2) };
    return MonitorFromPoint(*to, MONITOR_DEFAULTTONULL) != NULL;
}
// The apps that draw their cursor themselves tell it to those who read the screen aloud.
static bool aloud(HWND w, POINT *to) {
    HMODULE lib = LoadLibraryW(L"oleacc.dll");
    typedef HRESULT (WINAPI *Ask)(HWND, DWORD, REFIID, void **);
    Ask ask = lib ? (Ask)(void *)GetProcAddress(lib, "AccessibleObjectFromWindow") : NULL;
    IAccessible *a = NULL;
    static const IID accessible = { 0x618736e0, 0x3c3d, 0x11cf, { 0x81, 0x0c, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
    bool ok = false;
    if (ask && ask(w, (DWORD)OBJID_CARET, &accessible, (void **)&a) == S_OK && a) {
        VARIANT self = { 0 };
        self.vt = VT_I4;
        LONG x = 0, y = 0, cx = 0, cy = 0;
        ok = IAccessible_accLocation(a, &x, &y, &cx, &cy, self) == S_OK && told(x, y, cx, cy, to);
        IAccessible_Release(a);
    }
    return ok;
}
// Or else the text that is written in, and at least its box.
static bool read_out(POINT *to, RECT *box) {
    static const CLSID maker = { 0xff48dba4, 0x60ef, 0x4201, { 0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e } };
    static const IID automation = { 0x30cbe57d, 0xd9d0, 0x452a, { 0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee } };
    static const IID text2 = { 0x506a921a, 0xfcc9, 0x409f, { 0xb2, 0x3b, 0x37, 0xeb, 0x74, 0x10, 0x68, 0x72 } };
    IUIAutomation *u = NULL;
    IUIAutomationElement *e = NULL;
    IUIAutomationTextPattern2 *t = NULL;
    IUIAutomationTextRange *r = NULL;
    SAFEARRAY *all = NULL;
    bool ok = false;
    if (CoCreateInstance(&maker, NULL, CLSCTX_INPROC_SERVER, &automation, (void **)&u) == S_OK && u && IUIAutomation_GetFocusedElement(u, &e) == S_OK && e) {
        RECT b = { 0 };
        if (IUIAutomationElement_get_CurrentBoundingRectangle(e, &b) == S_OK && b.right > b.left && b.bottom > b.top) *box = b;
        BOOL on = FALSE;
        if (IUIAutomationElement_GetCurrentPatternAs(e, 10024, &text2, (void **)&t) == S_OK && t && IUIAutomationTextPattern2_GetCaretRange(t, &on, &r) == S_OK && r) {
            // An empty range has no box: that of the letter after it.
            for (int more = 0; more < 2 && !ok; more++) {
                if (more) IUIAutomationTextRange_ExpandToEnclosingUnit(r, TextUnit_Character);
                double *v = NULL;
                LONG last = -1;
                if (IUIAutomationTextRange_GetBoundingRectangles(r, &all) == S_OK && all && SafeArrayGetUBound(all, 1, &last) == S_OK && last >= 3 && SafeArrayAccessData(all, (void **)&v) == S_OK) {
                    ok = told(v[0], v[1], 0, v[3], to);
                    SafeArrayUnaccessData(all);
                }
                if (all) { SafeArrayDestroy(all); all = NULL; }
            }
        }
    }
    if (r) IUIAutomationTextRange_Release(r);
    if (t) IUIAutomationTextPattern2_Release(t);
    if (e) IUIAutomationElement_Release(e);
    if (u) IUIAutomation_Release(u);
    return ok;
}
static DWORD WINAPI look(void *turn) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HWND w = GetForegroundWindow();
    GUITHREADINFO g = { .cbSize = sizeof g };
    RECT box = { 0 };
    POINT at = { 0, 0 };
    bool ok = false;
    if (w && GetGUIThreadInfo(GetWindowThreadProcessId(w, NULL), &g)) {
        if (g.hwndCaret && g.rcCaret.bottom > g.rcCaret.top) {
            POINT p = { g.rcCaret.left, (g.rcCaret.top + g.rcCaret.bottom) / 2 };
            ok = ClientToScreen(g.hwndCaret, &p);
            at = p;
        }
        if (g.hwndFocus) GetWindowRect(g.hwndFocus, &box);
    }
    if (w && box.right <= box.left) GetWindowRect(w, &box);
    if (w && !ok) {
        HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
        ok = aloud(g.hwndFocus ? g.hwndFocus : w, &at) || read_out(&at, &box);
        if (SUCCEEDED(com)) CoUninitialize();
    }
    if (!ok && box.right > box.left) {
        ok = GetCursorPos(&at) && PtInRect(&box, at);
        if (!ok) { at = (POINT){ (box.left + box.right) / 2, (box.top + box.bottom) / 2 }; ok = true; }
    }
    // An app that took long to answer does not undo what was found since.
    AcquireSRWLockExclusive(&R.lock);
    if (ok && (LONG)(LONG_PTR)turn == R.aims) { R.aim = at; R.aimed = true; }
    ReleaseSRWLockExclusive(&R.lock);
    return 0;
}
void dictation_reach_aim(uint32_t fresh) {
    AcquireSRWLockExclusive(&R.lock);
    LONG turn = ++R.aims;
    if (fresh) R.aimed = false;
    ReleaseSRWLockExclusive(&R.lock);
    HANDLE t = CreateThread(NULL, 0, look, (void *)(LONG_PTR)turn, 0, NULL);
    if (t) CloseHandle(t);
}
uint32_t dictation_reach_aimed(int32_t *x, int32_t *up) {
    AcquireSRWLockShared(&R.lock);
    bool ok = R.aimed;
    POINT at = R.aim;
    ReleaseSRWLockShared(&R.lock);
    DPI_AWARENESS_CONTEXT was = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    MONITORINFO m = { .cbSize = sizeof m };
    if (!GetMonitorInfoW(screen(), &m)) ok = false;
    SetThreadDpiAwarenessContext(was);
    *x = at.x - (m.rcWork.left + m.rcWork.right) / 2;
    *up = m.rcWork.bottom - at.y;
    return ok;
}

void dictation_reach_font(const uint8_t *file, uint64_t len) { DWORD n = 0; AddFontMemResourceEx((void *)(uintptr_t)file, (DWORD)len, NULL, &n); }

uint64_t dictation_reach_text(const uint8_t *text, uint64_t len, float px, uint32_t weight, uint8_t *to, uint64_t cap) {
    wchar_t u[2048];
    int n = len && len < 8192 ? MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, u, 2047) : 0;
    if (n <= 0 || px < 1) return 0;
    // Drawn four times as wide and as high, then brought down: GDI's own edges are rough.
    enum { K = 4 };
    HDC dc = CreateCompatibleDC(NULL);
    HFONT f = CreateFontW(-(int)(px * K + 0.5f), 0, 0, 0, (int)weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Onest");
    HGDIOBJ old_font = SelectObject(dc, f);
    TEXTMETRICW m;
    SIZE s = { 0 };
    GetTextMetricsW(dc, &m);
    GetTextExtentPoint32W(dc, u, n, &s);
    int w = (s.cx + K - 1) / K + 2, h = (m.tmHeight + K - 1) / K + 2, up = m.tmAscent / K + 1;
    uint64_t answer = 0;
    if (w > 0 && h > 0 && (uint64_t)w * (uint64_t)h <= cap) {
        BITMAPINFO i = { .bmiHeader = { .biSize = sizeof(BITMAPINFOHEADER), .biWidth = w * K, .biHeight = -h * K, .biPlanes = 1, .biBitCount = 32 } };
        uint8_t *p = NULL;
        HBITMAP b = CreateDIBSection(NULL, &i, DIB_RGB_COLORS, (void **)&p, NULL, 0);
        if (b && p) {
            HGDIOBJ old = SelectObject(dc, b);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            ExtTextOutW(dc, K, up * K - m.tmAscent, 0, NULL, u, (UINT)n, NULL);
            GdiFlush();
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                uint32_t sum = 0;
                for (int j = 0; j < K; j++) for (int k = 0; k < K; k++) sum += p[((size_t)(y * K + j) * (size_t)(w * K) + (size_t)(x * K + k)) * 4 + 1];
                to[(size_t)y * (size_t)w + (size_t)x] = (uint8_t)(sum / (K * K));
            }
            SelectObject(dc, old);
            answer = (uint64_t)w << 32 | (uint64_t)up << 16 | (uint64_t)h;
        }
        if (b) DeleteObject(b);
    }
    SelectObject(dc, old_font);
    DeleteObject(f);
    DeleteDC(dc);
    return answer;
}

uint32_t dictation_reach_letter(uint32_t k) {
    uint32_t scan = 0;
    for (int i = 0; i < PLACES; i++) if (places[i].key == k) { scan = places[i].scan; break; }
    if (!scan) return 0;
    HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), NULL));
    UINT got = MapVirtualKeyExW(MapVirtualKeyExW(scan, MAPVK_VSC_TO_VK_EX, layout), MAPVK_VK_TO_CHAR, layout);
    // Letters are the capital ones of Latin there: what the key really writes is asked for.
    BYTE none[256] = { 0 };
    wchar_t u[8];
    int n = ToUnicodeEx(MapVirtualKeyExW(scan, MAPVK_VSC_TO_VK_EX, layout), scan, none, u, 8, 4, layout);
    if (n == 0) return got & 0xffff;
    return u[0];
}

uint64_t dictation_reach_tongue(uint8_t *to, uint64_t cap) {
    wchar_t u[LOCALE_NAME_MAX_LENGTH];
    int n = GetUserDefaultLocaleName(u, LOCALE_NAME_MAX_LENGTH);
    if (n <= 1) return 0;
    int got = WideCharToMultiByte(CP_UTF8, 0, u, n - 1, (char *)to, (int)cap, NULL, NULL);
    return got > 0 ? (uint64_t)got : 0;
}

static BOOL CALLBACK seen_one(HWND w, LPARAM seen) {
    DWORD whose = 0;
    GetWindowThreadProcessId(w, &whose);
    if (whose != GetCurrentProcessId() || !IsWindowVisible(w) || IsIconic(w)) return TRUE;
    *(uint32_t *)seen = 1;
    return FALSE;
}
uint32_t dictation_reach_quits(void) { return 0; }
uint32_t dictation_reach_calm(void) { BOOL moves = TRUE; SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0); return !moves; }
uint32_t dictation_reach_seen(void) { uint32_t seen = 0; EnumWindows(seen_one, (LPARAM)&seen); return seen; }

int32_t dictation_reach_zone(void) {
    TIME_ZONE_INFORMATION z;
    DWORD how = GetTimeZoneInformation(&z);
    return -60 * (int32_t)(z.Bias + (how == TIME_ZONE_ID_DAYLIGHT ? z.DaylightBias : how == TIME_ZONE_ID_STANDARD ? z.StandardBias : 0));
}

uint32_t dictation_reach_boot(uint32_t set) {
    static const wchar_t place[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", name[] = L"Bloodtype";
    if (set == 1) {
        wchar_t me[1024] = L"\"";
        DWORD n = GetModuleFileNameW(NULL, me + 1, 1000);
        if (n && n < 1000) { wcscpy(me + 1 + n, L"\" --quiet"); RegSetKeyValueW(HKEY_CURRENT_USER, place, name, REG_SZ, me, (DWORD)((wcslen(me) + 1) * sizeof *me)); }
    } else if (set == 0) RegDeleteKeyValueW(HKEY_CURRENT_USER, place, name);
    return RegGetValueW(HKEY_CURRENT_USER, place, name, RRF_RT_REG_SZ, NULL, NULL, NULL) == ERROR_SUCCESS;
}

void dictation_reach_copy(const uint8_t *text, uint64_t len) {
    if (len == 0 || len > 1u << 24 || !OpenClipboard(R.window)) return;
    int n = MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, NULL, 0);
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, ((size_t)n + 1) * sizeof(wchar_t));
    wchar_t *u = g ? GlobalLock(g) : NULL;
    if (u) {
        MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, u, n);
        u[n] = 0;
        GlobalUnlock(g);
        EmptyClipboard();
        if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
    }
    CloseClipboard();
}

uint64_t dictation_reach_front(void) { return (uint64_t)(uintptr_t)GetForegroundWindow(); }

uint64_t dictation_reach_front_name(uint8_t *to, uint64_t cap) {
    DWORD id = 0, n = 1024;
    wchar_t path[1024];
    GetWindowThreadProcessId(GetForegroundWindow(), &id);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!p) return 0;
    BOOL ok = QueryFullProcessImageNameW(p, 0, path, &n);
    CloseHandle(p);
    if (!ok) return 0;
    // The name its maker gave it, or else that of its file.
    DWORD unused = 0, size = GetFileVersionInfoSizeW(path, &unused);
    wchar_t *said = NULL;
    UINT long_ = 0;
    void *all = size ? malloc(size) : NULL;
    if (all && GetFileVersionInfoW(path, 0, size, all)) {
        struct { WORD tongue, page; } *t = NULL;
        UINT some = 0;
        if (VerQueryValueW(all, L"\\VarFileInfo\\Translation", (void **)&t, &some) && some >= sizeof *t) {
            wchar_t where[64];
            wsprintfW(where, L"\\StringFileInfo\\%04x%04x\\FileDescription", t->tongue, t->page);
            if (!VerQueryValueW(all, where, (void **)&said, &long_) || long_ < 2) said = NULL;
        }
    }
    wchar_t *file = wcsrchr(path, L'\\');
    file = file ? file + 1 : path;
    wchar_t *dot = wcsrchr(file, L'.');
    if (dot) *dot = 0;
    const wchar_t *name = said ? said : file;
    int got = WideCharToMultiByte(CP_UTF8, 0, name, (int)wcslen(name), (char *)to, (int)cap, NULL, NULL);
    free(all);
    return got > 0 ? (uint64_t)got : 0;
}

// How trusted a process is; 0 when it cannot be read.
static DWORD trust(HANDLE process) {
    HANDLE token;
    DWORD level = 0, n = 0;
    union { TOKEN_MANDATORY_LABEL label; uint8_t room[128]; } u;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) return 0;
    if (GetTokenInformation(token, TokenIntegrityLevel, &u, sizeof u, &n))
        level = *GetSidSubAuthority(u.label.Label.Sid, (DWORD)(*GetSidSubAuthorityCount(u.label.Label.Sid) - 1));
    CloseHandle(token);
    return level;
}

// Windows drops, without a word, what is typed in an app of the administrator.
static bool locked(HWND w) {
    DWORD id = 0;
    GetWindowThreadProcessId(w, &id);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!p) return GetLastError() == ERROR_ACCESS_DENIED;
    DWORD theirs = trust(p);
    CloseHandle(p);
    return theirs > trust(GetCurrentProcess());
}

// The field of Notepad on Windows 11 loses most of what is typed in one go: it is given the words themselves. NULL: another field.
static HWND given(HWND w) {
    GUITHREADINFO g = { .cbSize = sizeof g };
    wchar_t name[32];
    if (!GetGUIThreadInfo(GetWindowThreadProcessId(w, NULL), &g) || !g.hwndFocus) return NULL;
    if (!GetClassNameW(g.hwndFocus, name, 32) || wcscmp(name, L"RichEditD2DPT")) return NULL;
    return GetWindowLongPtrW(g.hwndFocus, GWL_STYLE) & ES_READONLY ? NULL : g.hwndFocus;
}

int32_t dictation_reach_write(const uint8_t *text, uint64_t len, uint64_t front) {
    if (len == 0) return REACH_DONE;
    if (len > 1u << 20) return REACH_FAILED;
    HWND w = GetForegroundWindow();
    if (!w) return REACH_NOWHERE;
    if (front && (uint64_t)(uintptr_t)w != front) return REACH_MOVED;
    if (locked(w)) return REACH_LOCKED;
    // Letters typed with Ctrl or Alt down are shortcuts: they are waited for, then let go.
    static const int mods[] = { VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LWIN, VK_RWIN, VK_LSHIFT, VK_RSHIFT };
    enum { MODS = sizeof mods / sizeof *mods };
    for (int wait = 0; wait < 40; wait++) {
        bool any = false;
        for (int i = 0; i < MODS; i++) any |= (GetAsyncKeyState(mods[i]) & 0x8000) != 0;
        if (!any) break;
        Sleep(10);
    }
    int units = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)text, (int)len, NULL, 0);
    if (units <= 0) return REACH_FAILED;
    wchar_t *u = malloc((size_t)units * sizeof *u);
    INPUT *in = malloc(((size_t)units * 4 + MODS) * sizeof *in);
    if (!u || !in) { free(u); free(in); return REACH_FAILED; }
    MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, u, units);
    HWND field = given(w);
    if (field) {
        wchar_t *line = (wchar_t *)in;
        DWORD_PTR unused;
        memcpy(line, u, (size_t)units * sizeof *u);
        line[units] = 0;
        // As typed: it can be undone. One that does not answer may still write it later: it is not written twice.
        LRESULT ok = SendMessageTimeoutW(field, EM_REPLACESEL, TRUE, (LPARAM)line, SMTO_ABORTIFHUNG, 2000, &unused);
        free(u);
        free(in);
        return ok ? REACH_DONE : REACH_FAILED;
    }
    UINT n = 0;
    for (int i = 0; i < MODS; i++) if (GetAsyncKeyState(mods[i]) & 0x8000) in[n++] = key((WORD)mods[i], 0, KEYEVENTF_KEYUP | (mods[i] == VK_RCONTROL || mods[i] == VK_RMENU || mods[i] == VK_LWIN || mods[i] == VK_RWIN ? KEYEVENTF_EXTENDEDKEY : 0));
    for (int i = 0; i < units; i++) {
        if (u[i] == L'\r') continue;
        if (u[i] == L'\n') {
            // Enter alone would send the message in a chat.
            in[n++] = key(VK_SHIFT, 0, 0); in[n++] = key(VK_RETURN, 0, 0);
            in[n++] = key(VK_RETURN, 0, KEYEVENTF_KEYUP); in[n++] = key(VK_SHIFT, 0, KEYEVENTF_KEYUP);
        } else { in[n++] = key(0, u[i], KEYEVENTF_UNICODE); in[n++] = key(0, u[i], KEYEVENTF_UNICODE | KEYEVENTF_KEYUP); }
    }
    // In one go, so that nothing the person types falls in the middle.
    UINT sent = SendInput(n, in, sizeof *in);
    free(u);
    free(in);
    return sent == n ? REACH_DONE : REACH_LOCKED;
}

void dictation_reach_give_back(void) {
    // HeapOptimizeResources and its first version, that the headers of older Windows lack.
    struct { DWORD version, flags; } all = { 1, 0 };
    HeapSetInformation(NULL, (HEAP_INFORMATION_CLASS)3, &all, sizeof all);
    HANDLE heaps[64];
    DWORD n = GetProcessHeaps(64, heaps);
    for (DWORD i = 0; i < n && i < 64; i++) HeapCompact(heaps[i], 0);
}
uint32_t dictation_reach_touched(void) { bool t = R.touched; R.touched = false; return t; }
uint32_t dictation_reach_typed(void) { ULONGLONG at = R.typed, now = GetTickCount64(); return !at || now - at > UINT32_MAX ? UINT32_MAX : (uint32_t)(now - at); }

// What was written, looked at again, by a thread that lives as long as it is. `turn`, `read` and `asked` are under the lock.
#define FARTHEST 20000
typedef struct { LONG turn; int len; wchar_t text[]; } Follow;
static struct { LONG turn; bool asked, fresh; char *read; int size; HANDLE wake; } F;
static bool same_text(const wchar_t *a, const wchar_t *b, int n) {
    for (int i = 0; i < n; i++) {
        wchar_t x = a[i], y = b[i];
        // Editors change some marks by themselves.
        if (x == 0xa0 || x == 0x202f) x = L' '; if (y == 0xa0 || y == 0x202f) y = L' ';
        if (x == 0x2019) x = L'\''; if (y == 0x2019) y = L'\'';
        if (x != y) return false;
    }
    return true;
}
// The place of `f` in the field that is written in: how many letters are before it, and after it.
static IUIAutomationTextPattern *found(IUIAutomation *u, const Follow *f, int *from, int *rest) {
    static const IID text1 = { 0x32eba289, 0x3583, 0x42c9, { 0x9c, 0x59, 0x3b, 0x6d, 0x9a, 0x1e, 0x9b, 0x6a } };
    IUIAutomationElement *e = NULL;
    IUIAutomationTextPattern *t = NULL;
    IUIAutomationTextRangeArray *all = NULL;
    IUIAutomationTextRange *r = NULL, *q = NULL;
    BSTR s = NULL;
    BOOL secret = TRUE;
    bool ok = false;
    int n = 0, m = 0;
    if (IUIAutomation_GetFocusedElement(u, &e) == S_OK && e && IUIAutomationElement_get_CurrentIsPassword(e, &secret) == S_OK && !secret
        && IUIAutomationElement_GetCurrentPatternAs(e, 10014, &text1, (void **)&t) == S_OK && t
        && IUIAutomationTextPattern_GetSelection(t, &all) == S_OK && all && IUIAutomationTextRangeArray_get_Length(all, &n) == S_OK && n == 1
        && IUIAutomationTextRangeArray_GetElement(all, 0, &r) == S_OK && r
        && IUIAutomationTextRange_CompareEndpoints(r, TextPatternRangeEndpoint_Start, r, TextPatternRangeEndpoint_End, &n) == S_OK && n == 0
        && IUIAutomationTextRange_Clone(r, &q) == S_OK && q
        && IUIAutomationTextRange_MoveEndpointByUnit(q, TextPatternRangeEndpoint_End, TextUnit_Character, FARTHEST, rest) == S_OK && *rest < FARTHEST
        && IUIAutomationTextRange_MoveEndpointByUnit(r, TextPatternRangeEndpoint_Start, TextUnit_Character, -f->len, &m) == S_OK && m == -f->len
        && IUIAutomationTextRange_GetText(r, f->len + 1, &s) == S_OK && s && (int)SysStringLen(s) == f->len && same_text(s, f->text, f->len)
        && IUIAutomationTextRange_MoveEndpointByUnit(r, TextPatternRangeEndpoint_Start, TextUnit_Character, -FARTHEST, &m) == S_OK && m > -FARTHEST) {
        *from = -m;
        ok = true;
    }
    if (s) SysFreeString(s);
    if (q) IUIAutomationTextRange_Release(q);
    if (r) IUIAutomationTextRange_Release(r);
    if (all) IUIAutomationTextRangeArray_Release(all);
    if (e) IUIAutomationElement_Release(e);
    if (t && !ok) { IUIAutomationTextPattern_Release(t); t = NULL; }
    return t;
}
static void read_again(IUIAutomationTextPattern *t, const Follow *f, int from, int rest) {
    IUIAutomationTextRange *r = NULL;
    BSTR s = NULL;
    int m = 0, after = 0;
    if (IUIAutomationTextPattern_get_DocumentRange(t, &r) == S_OK && r
        && IUIAutomationTextRange_MoveEndpointByRange(r, TextPatternRangeEndpoint_End, r, TextPatternRangeEndpoint_Start) == S_OK
        && (!from || (IUIAutomationTextRange_MoveEndpointByUnit(r, TextPatternRangeEndpoint_End, TextUnit_Character, from, &m) == S_OK && m == from))
        && IUIAutomationTextRange_MoveEndpointByRange(r, TextPatternRangeEndpoint_Start, r, TextPatternRangeEndpoint_End) == S_OK
        && IUIAutomationTextRange_MoveEndpointByUnit(r, TextPatternRangeEndpoint_End, TextUnit_Character, FARTHEST, &after) == S_OK) {
        int many = after - rest;
        if (many > f->len + 64) many = f->len + 64;
        if (many <= 0 || (IUIAutomationTextRange_MoveEndpointByRange(r, TextPatternRangeEndpoint_End, r, TextPatternRangeEndpoint_Start) == S_OK
            && IUIAutomationTextRange_MoveEndpointByUnit(r, TextPatternRangeEndpoint_End, TextUnit_Character, many, &m) == S_OK && IUIAutomationTextRange_GetText(r, many, &s) == S_OK && s)) {
            int n = s ? (int)SysStringLen(s) : 0, size = n ? WideCharToMultiByte(CP_UTF8, 0, s, n, NULL, 0, NULL, NULL) : 0;
            char *to = malloc((size_t)size + 1);
            if (to && size) WideCharToMultiByte(CP_UTF8, 0, s, n, to, size, NULL, NULL);
            AcquireSRWLockExclusive(&R.lock);
            if (to && F.turn == f->turn) { char *old = F.read; F.read = to; F.size = size; F.fresh = true; to = old; }
            ReleaseSRWLockExclusive(&R.lock);
            free(to);
        }
    }
    if (s) SysFreeString(s);
    if (r) IUIAutomationTextRange_Release(r);
}
static DWORD WINAPI follow(void *what) {
    static const CLSID maker = { 0xff48dba4, 0x60ef, 0x4201, { 0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e } };
    static const IID automation = { 0x30cbe57d, 0xd9d0, 0x452a, { 0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee } };
    Follow *f = what;
    HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IUIAutomation *u = NULL;
    IUIAutomationTextPattern *t = NULL;
    int from = 0, rest = 0;
    bool ok = CoCreateInstance(&maker, NULL, CLSCTX_INPROC_SERVER, &automation, (void **)&u) == S_OK && u;
    // The app takes a moment to have written it all.
    static const DWORD waits[] = { 150, 250, 500, 900 };
    for (int i = 0; ok && !t && i < 4 && f->turn == F.turn; i++) { Sleep(waits[i]); t = found(u, f, &from, &rest); }
    while (t) {
        AcquireSRWLockExclusive(&R.lock);
        bool on = F.turn == f->turn, asked = F.asked;
        if (on) F.asked = false;
        ReleaseSRWLockExclusive(&R.lock);
        if (!on) break;
        if (asked) read_again(t, f, from, rest); else WaitForSingleObject(F.wake, 1000);
    }
    if (t) IUIAutomationTextPattern_Release(t);
    if (u) IUIAutomation_Release(u);
    if (SUCCEEDED(com)) CoUninitialize();
    free(f);
    return 0;
}
uint32_t dictation_reach_follows(void) { return 1; }
void dictation_reach_unfollow(void) {
    AcquireSRWLockExclusive(&R.lock);
    F.turn++;
    F.asked = F.fresh = false;
    free(F.read);
    F.read = NULL;
    ReleaseSRWLockExclusive(&R.lock);
    if (F.wake) SetEvent(F.wake);
}
void dictation_reach_follow(const uint8_t *text, uint64_t len) {
    dictation_reach_unfollow();
    if (!len || len > 32768) return;
    if (!F.wake) F.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    int n = MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, NULL, 0);
    Follow *f = n > 0 ? malloc(sizeof *f + (size_t)n * sizeof(wchar_t)) : NULL;
    if (!f) return;
    MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, f->text, n);
    f->len = n;
    f->turn = F.turn;
    HANDLE t = CreateThread(NULL, 0, follow, f, 0, NULL);
    if (t) CloseHandle(t); else free(f);
}
void dictation_reach_reread(void) {
    AcquireSRWLockExclusive(&R.lock);
    F.asked = true;
    ReleaseSRWLockExclusive(&R.lock);
    if (F.wake) SetEvent(F.wake);
}
uint64_t dictation_reach_reading(uint8_t *to, uint64_t cap) {
    uint64_t got = 0;
    AcquireSRWLockExclusive(&R.lock);
    if (F.fresh && (uint64_t)F.size <= cap) { memcpy(to, F.read, (size_t)F.size); got = (uint64_t)F.size + 1; }
    F.fresh = false;
    ReleaseSRWLockExclusive(&R.lock);
    return got;
}
uint32_t dictation_reach_allowed(uint32_t ask) { (void)ask; return 1; }
