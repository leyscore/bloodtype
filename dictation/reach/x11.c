// Linux, X11: raw keys heard on the root window, a picture that floats, and typed input. Wayland tells no app about keys
// pressed elsewhere: there, `start` answers REACH_NOT_HERE unless X11 apps are what is in front.
#include "reach.h"
#include "icon_x11.h"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/XKBlib.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/shape.h>
#include <fontconfig/fontconfig.h>
#include <freetype/ftoutln.h>
#include <hb-ft.h>
#include <hb.h>
#include <malloc.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MOST 64u

typedef struct { uint32_t what; uint64_t at; } Event;

static struct {
    pthread_mutex_t lock;
    pthread_cond_t came;
    Event ring[MOST];
    uint32_t from, count;
    pthread_t thread;
    // One connection to listen, one to act: neither waits for the other.
    Display *ears, *hands;
    int xi, pipe[2];
    uint32_t a, b, grabbed;
    bool down[256], held, running, bar, touched;
    // When the person typed last; 0: not yet.
    volatile uint64_t typed;
    // What we type ourselves is heard too: until then, keys are not listened to.
    uint64_t deaf;
    Window called, bubble, icon;
    uint8_t *picture;
    uint32_t w, h, side;
    bool touch, shown;
    int right, up, aim_x, aim_up;
    bool aimed;
} R = { .lock = PTHREAD_MUTEX_INITIALIZER, .came = PTHREAD_COND_INITIALIZER };

static uint64_t now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000; }

static void say(uint32_t what) {
    pthread_mutex_lock(&R.lock);
    if (R.count < MOST) R.ring[(R.from + R.count++) % MOST] = (Event){ what, now_ms() };
    pthread_cond_signal(&R.came);
    pthread_mutex_unlock(&R.lock);
}

// USB numbers of the keys, by the code Linux gives them; X adds 8 to it.
static const uint8_t keys[128] = {
    [1] = 41, [2] = 30, [3] = 31, [4] = 32, [5] = 33, [6] = 34, [7] = 35, [8] = 36, [9] = 37, [10] = 38, [11] = 39, [12] = 45, [13] = 46, [14] = 42, [15] = 43,
    [16] = 20, [17] = 26, [18] = 8, [19] = 21, [20] = 23, [21] = 28, [22] = 24, [23] = 12, [24] = 18, [25] = 19, [26] = 47, [27] = 48, [28] = 40, [29] = 224,
    [30] = 4, [31] = 22, [32] = 7, [33] = 9, [34] = 10, [35] = 11, [36] = 13, [37] = 14, [38] = 15, [39] = 51, [40] = 52, [41] = 53, [42] = 225, [43] = 49,
    [44] = 29, [45] = 27, [46] = 6, [47] = 25, [48] = 5, [49] = 17, [50] = 16, [51] = 54, [52] = 55, [53] = 56, [54] = 229, [56] = 226, [57] = 44, [58] = 57,
    [59] = 58, [60] = 59, [61] = 60, [62] = 61, [63] = 62, [64] = 63, [65] = 64, [66] = 65, [67] = 66, [68] = 67, [86] = 100, [87] = 68, [88] = 69,
    [97] = 228, [100] = 230, [125] = 227, [126] = 231, [127] = 101,
};
static uint32_t key_of(int code) { return code >= 8 && code < 136 ? keys[code - 8] : 0; }
static KeyCode code_of(uint32_t key) { for (int i = 0; i < 128; i++) if (keys[i] == key && key) return (KeyCode)(i + 8); return 0; }
static bool modifier(uint32_t key) { return key >= 224 && key <= 231; }
// In a pair, a left key and a right one are the same: nobody looks for which Ctrl it was.
static bool is_down(uint32_t key) { return R.down[key] || (R.b && modifier(key) && R.down[key ^ 4]); }
static bool ours(uint32_t key) { return key && (key == R.a || key == R.b || (R.b && modifier(key) && ((key ^ 4) == R.a || (key ^ 4) == R.b))); }

static int let_go(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }

static Window active(Display *d) {
    Atom kind;
    int form;
    unsigned long n = 0, left;
    unsigned char *got = NULL;
    Window w = 0;
    if (XGetWindowProperty(d, DefaultRootWindow(d), XInternAtom(d, "_NET_ACTIVE_WINDOW", False), 0, 1, False, XA_WINDOW, &kind, &form, &n, &left, &got) == Success && got) {
        if (n) w = *(Window *)(void *)got;
        XFree(got);
    }
    // With a window manager that says so, none is none: the focus is then on a window of its own, where words would be lost.
    if (w) return w;
    got = NULL;
    if (XGetWindowProperty(d, DefaultRootWindow(d), XInternAtom(d, "_NET_SUPPORTING_WM_CHECK", False), 0, 1, False, XA_WINDOW, &kind, &form, &n, &left, &got) == Success && got) { XFree(got); if (n) return 0; }
    int how;
    XGetInputFocus(d, &w, &how);
    return w == PointerRoot ? 0 : w;
}
static long process_of(Display *d, Window w) {
    Atom kind;
    int form;
    unsigned long n = 0, left;
    unsigned char *got = NULL;
    long id = 0;
    if (w && XGetWindowProperty(d, w, XInternAtom(d, "_NET_WM_PID", False), 0, 1, False, XA_CARDINAL, &kind, &form, &n, &left, &got) == Success && got) {
        if (n) id = *(long *)(void *)got;
        XFree(got);
    }
    return id;
}

static void heard(uint32_t k, bool down) {
    if (down && !ours(k)) R.typed = now_ms();
    if (!k) { R.touched |= down; if (down && R.held) say(REACH_OTHER); return; }
    bool again = R.down[k] == down;
    R.down[k] = down;
    if (again) return;
    if (!R.a) { if (process_of(R.ears, active(R.ears)) == getpid()) say((down ? REACH_KEY_DOWN : REACH_KEY_UP) | k << 8); return; }
    if (ours(k)) {
        bool all = is_down(R.a) && (!R.b || is_down(R.b));
        if (all != R.held) { R.held = all; say(all ? REACH_DOWN : REACH_UP); }
        return;
    }
    if (!down) return;
    R.touched = true;
    if (k == 41) say(REACH_ESCAPE); else if (R.held) say(REACH_OTHER);
}

// The key that is not a modifier is kept from the apps: F1 would open their help.
static void grab(void) {
    Display *d = R.ears;
    if (R.grabbed) XUngrabKey(d, (int)R.grabbed, AnyModifier, DefaultRootWindow(d));
    R.grabbed = 0;
    uint32_t k = R.a && !modifier(R.a) ? R.a : R.b && !modifier(R.b) ? R.b : 0;
    uint32_t m = k == R.a ? R.b : R.a;
    if (k) {
        unsigned with = m == 0 ? 0 : (m & 3) == 0 ? ControlMask : (m & 3) == 1 ? ShiftMask : (m & 3) == 2 ? Mod1Mask : Mod4Mask;
        R.grabbed = code_of(k);
        // Num lock and caps lock count as modifiers.
        for (unsigned i = 0; i < 4; i++) XGrabKey(d, (int)R.grabbed, with | (i & 1 ? LockMask : 0) | (i & 2 ? Mod2Mask : 0), DefaultRootWindow(d), False, GrabModeAsync, GrabModeAsync);
    }
    XSync(d, False);
}

static Visual *deep(Display *d) { XVisualInfo v; return XMatchVisualInfo(d, DefaultScreen(d), 32, TrueColor, &v) ? v.visual : NULL; }
static Window make(Display *d, Visual *v, uint32_t w, uint32_t h) {
    // Without the press, the window manager would get the release too.
    XSetWindowAttributes a = { .override_redirect = True, .colormap = XCreateColormap(d, DefaultRootWindow(d), v, AllocNone), .event_mask = ButtonPressMask | ButtonReleaseMask | ExposureMask | StructureNotifyMask };
    return XCreateWindow(d, DefaultRootWindow(d), 0, 0, w, h, 0, 32, InputOutput, v, CWOverrideRedirect | CWColormap | CWEventMask | CWBorderPixel | CWBackPixel, &a);
}
static void put(Display *d, Window to, Visual *v, const uint8_t *rgba, uint32_t w, uint32_t h) {
    uint8_t *p = malloc((size_t)w * h * 4);
    if (!p) return;
    for (size_t i = 0; i < (size_t)w * h * 4; i += 4) { p[i] = rgba[i + 2]; p[i + 1] = rgba[i + 1]; p[i + 2] = rgba[i]; p[i + 3] = rgba[i + 3]; }
    XImage *m = XCreateImage(d, v, 32, ZPixmap, 0, (char *)p, w, h, 32, 0);
    GC g = XCreateGC(d, to, 0, NULL);
    XPutImage(d, to, g, m, 0, 0, 0, 0, w, h);
    XFreeGC(d, g);
    XDestroyImage(m);
}

// The desk without its bars.
static void room(Display *d, int *x, int *y, int *w, int *h) {
    *x = *y = 0;
    *w = DisplayWidth(d, DefaultScreen(d));
    *h = DisplayHeight(d, DefaultScreen(d));
    Atom kind;
    int form;
    unsigned long n = 0, left;
    unsigned char *got = NULL;
    if (XGetWindowProperty(d, DefaultRootWindow(d), XInternAtom(d, "_NET_WORKAREA", False), 0, 4, False, XA_CARDINAL, &kind, &form, &n, &left, &got) != Success || !got) return;
    if (n == 4) { long *a = (long *)(void *)got; *x = (int)a[0]; *y = (int)a[1]; *w = (int)a[2]; *h = (int)a[3]; }
    XFree(got);
}

static void show_picture(void) {
    Display *d = R.ears;
    Visual *v = deep(d);
    pthread_mutex_lock(&R.lock);
    uint8_t *p = R.picture;
    uint32_t w = R.w, h = R.h;
    int right = R.right, up = R.up;
    R.picture = NULL;
    pthread_mutex_unlock(&R.lock);
    if (!v) { free(p); return; }
    if (!p) { if (R.bubble && !w) { XUnmapWindow(d, R.bubble); R.shown = false; } XFlush(d); return; }
    if (!R.bubble) R.bubble = make(d, v, w, h);
    int x, y, sw, sh;
    room(d, &x, &y, &sw, &sh);
    // Clicks go through it, unless it asks something.
    XRectangle all = { 0, 0, (unsigned short)w, (unsigned short)h };
    XShapeCombineRectangles(d, R.bubble, ShapeInput, 0, 0, &all, R.touch ? 1 : 0, ShapeSet, 0);
    XMoveResizeWindow(d, R.bubble, x + (sw - (int)w) / 2 + right, y + sh - (int)h - up, w, h);
    if (!R.shown) { XMapRaised(d, R.bubble); R.shown = true; }
    put(d, R.bubble, v, p, w, h);
    XFlush(d);
    free(p);
}

// The icon in the bar, the way bars took them before Wayland. Without such a bar there is none: opening the app again
// opens its window.
static uint8_t *icon_px;
static void dock(void) {
    Display *d = R.ears;
    char name[32];
    snprintf(name, sizeof name, "_NET_SYSTEM_TRAY_S%d", DefaultScreen(d));
    Window bar = XGetSelectionOwner(d, XInternAtom(d, name, False));
    Visual *v = deep(d);
    if (!bar || !v || R.icon) return;
    R.icon = make(d, v, 24, 24);
    long info[2] = { 0, 1 };
    Atom x = XInternAtom(d, "_XEMBED_INFO", False);
    XChangeProperty(d, R.icon, x, x, 32, PropModeReplace, (unsigned char *)info, 2);
    XEvent e = { .xclient = { .type = ClientMessage, .window = bar, .message_type = XInternAtom(d, "_NET_SYSTEM_TRAY_OPCODE", False), .format = 32, .data.l = { CurrentTime, 0, (long)R.icon } } };
    XSendEvent(d, bar, False, NoEventMask, &e);
    XFlush(d);
}
static void paint_icon(void) {
    Display *d = R.ears;
    XWindowAttributes a;
    pthread_mutex_lock(&R.lock);
    if (R.icon && icon_px && R.side && XGetWindowAttributes(d, R.icon, &a) && a.width > 0 && a.width <= 256 && a.height > 0 && a.height <= 256) {
        uint32_t w = (uint32_t)a.width, h = (uint32_t)a.height, s = R.side;
        uint8_t *p = calloc((size_t)w * h, 4);
        // Each pixel is the mean of what it covers.
        if (p) for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) for (int c = 0; c < 4; c++) {
            uint32_t sum = 0, n = 0;
            for (uint32_t j = y * s / h; j < (y + 1) * s / h || n == 0; j++) for (uint32_t i = x * s / w; i < (x + 1) * s / w || i == x * s / w; i++) { sum += icon_px[(j * s + i) * 4 + (uint32_t)c]; n++; }
            p[(y * w + x) * 4 + (uint32_t)c] = (uint8_t)(sum / n);
        }
        if (p) put(d, R.icon, a.visual, p, w, h);
        free(p);
        XFlush(d);
    }
    pthread_mutex_unlock(&R.lock);
}

static void *listen(void *unused) {
    (void)unused;
    Display *d = R.ears;
    Atom call = XInternAtom(d, "BLOODTYPE_CALL", False);
    struct pollfd f[2] = { { ConnectionNumber(d), POLLIN, 0 }, { R.pipe[0], POLLIN, 0 } };
    while (true) {
        while (XPending(d)) {
            XEvent e;
            XNextEvent(d, &e);
            if (e.type == GenericEvent && e.xcookie.extension == R.xi && XGetEventData(d, &e.xcookie)) {
                XIRawEvent *r = e.xcookie.data;
                if (now_ms() > R.deaf) heard(key_of(r->detail), e.xcookie.evtype == XI_RawKeyPress);
                XFreeEventData(d, &e.xcookie);
            } else if (e.type == ButtonRelease && e.xbutton.window == R.bubble) say(REACH_CLICK | (uint32_t)(e.xbutton.x & 0xffff) << 8);
            else if (e.type == ButtonRelease && e.xbutton.window == R.icon) say(REACH_MENU | 1u << 8);
            else if ((e.type == Expose || e.type == ConfigureNotify) && e.xany.window == R.icon) paint_icon();
            else if (e.type == ClientMessage && e.xclient.message_type == call) say(REACH_CALLED);
            else if (e.type == MappingNotify) XRefreshKeyboardMapping(&e.xmapping);
        }
        if (poll(f, 2, -1) < 0) continue;
        if (f[1].revents) {
            char c = 0;
            if (read(R.pipe[0], &c, 1) != 1 || c == 'q') return NULL;
            if (c == 'f') show_picture();
            if (c == 'k') grab();
            if (c == 'i') { dock(); paint_icon(); }
        }
    }
}
static void tell(char c) { if (R.running && write(R.pipe[1], &c, 1) != 1) return; }

// Gives the window of this process its icon, once it is there. The toolkit that opens it knows of none.
static void *dress(void *unused) {
    (void)unused;
    Display *d = XOpenDisplay(NULL);
    if (!d) return NULL;
    Atom list = XInternAtom(d, "_NET_CLIENT_LIST", False), of = XInternAtom(d, "_NET_WM_PID", False);
    // Ten seconds at most. The property is made of `long`, whatever their size.
    for (int turn = 0, done = 0; turn < 100 && !done; turn++) {
        Atom kind;
        int bits;
        unsigned long many = 0, more;
        unsigned char *all = NULL;
        if (XGetWindowProperty(d, DefaultRootWindow(d), list, 0, 4096, False, XA_WINDOW, &kind, &bits, &many, &more, &all) != Success || bits != 32) many = 0;
        for (unsigned long i = 0; i < many && !done; i++) {
            Window w = ((Window *)(void *)all)[i];
            unsigned long one = 0;
            unsigned char *pid = NULL;
            if (XGetWindowProperty(d, w, of, 0, 1, False, XA_CARDINAL, &kind, &bits, &one, &more, &pid) == Success && bits == 32 && one == 1 && *(unsigned long *)(void *)pid == (unsigned long)getpid()) {
                enum { WORDS = sizeof window_icon / sizeof *window_icon };
                unsigned long *px = malloc(WORDS * sizeof *px);
                if (px) {
                    for (int k = 0; k < WORDS; k++) px[k] = window_icon[k];
                    XChangeProperty(d, w, XInternAtom(d, "_NET_WM_ICON", False), XA_CARDINAL, 32, PropModeReplace, (unsigned char *)px, WORDS);
                    free(px);
                }
                done = 1;
            }
            if (pid) XFree(pid);
        }
        if (all) XFree(all);
        XSync(d, False);
        if (!done) usleep(100000);
    }
    XCloseDisplay(d);
    return NULL;
}

int32_t dictation_reach_start(uint32_t bar) {
    if (R.running) return REACH_DONE;
    // The large pieces of a model are asked of the system one by one: freed, they go back to it at once. Kept in the pools
    // of each thread, tens of MB would stay after the model left.
    mallopt(M_MMAP_THRESHOLD, 4 << 20);
    XInitThreads();
    XSetErrorHandler(let_go);
    R.ears = XOpenDisplay(NULL);
    R.hands = XOpenDisplay(NULL);
    if (!R.ears || !R.hands) return REACH_NOT_HERE;
    Display *d = R.ears;
    R.bar = bar != 0;
    pthread_t dresser;
    if (!R.bar && pthread_create(&dresser, NULL, dress, NULL) == 0) pthread_detach(dresser);
    if (R.bar) {
        // One at a time: a second one wakes the first, and leaves.
        Atom one = XInternAtom(d, "BLOODTYPE", False);
        Window first = XGetSelectionOwner(d, one);
        if (first) {
            XEvent e = { .xclient = { .type = ClientMessage, .window = first, .message_type = XInternAtom(d, "BLOODTYPE_CALL", False), .format = 32 } };
            XSendEvent(d, first, False, NoEventMask, &e);
            XSync(d, False);
            return REACH_ALREADY;
        }
        R.called = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1, 1, 0, 0, 0);
        XSetSelectionOwner(d, one, R.called, CurrentTime);
    }
    int event, error, major = 2, minor = 1;
    if (!XQueryExtension(d, "XInputExtension", &R.xi, &event, &error) || XIQueryVersion(d, &major, &minor) != Success) return REACH_NOT_HERE;
    unsigned char bits[XIMaskLen(XI_LASTEVENT)] = { 0 };
    XISetMask(bits, XI_RawKeyPress);
    XISetMask(bits, XI_RawKeyRelease);
    XIEventMask mask = { XIAllMasterDevices, sizeof bits, bits };
    XISelectEvents(d, DefaultRootWindow(d), &mask, 1);
    XSync(d, False);
    if (pipe(R.pipe) != 0) return REACH_FAILED;
    R.running = pthread_create(&R.thread, NULL, listen, NULL) == 0;
    return R.running ? REACH_DONE : REACH_FAILED;
}

void dictation_reach_stop(void) {
    if (!R.running) return;
    tell('q');
    pthread_join(R.thread, NULL);
    XCloseDisplay(R.ears);
    XCloseDisplay(R.hands);
    close(R.pipe[0]);
    close(R.pipe[1]);
    R.running = R.shown = R.held = false;
    R.bubble = R.icon = 0;
}

void dictation_reach_keys(uint32_t a, uint32_t b) { R.held = false; R.b = b & 0xff; R.a = a & 0xff; tell('k'); }

uint32_t dictation_reach_next(uint32_t ms, uint64_t *at) {
    uint32_t what = 0;
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_sec += ms / 1000;
    t.tv_nsec += (long)(ms % 1000) * 1000000;
    if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; }
    pthread_mutex_lock(&R.lock);
    while (R.count == 0) if (pthread_cond_timedwait(&R.came, &R.lock, &t) != 0) break;
    *at = now_ms();
    if (R.count) { what = R.ring[R.from].what; *at = R.ring[R.from].at; R.from = (R.from + 1) % MOST; R.count--; }
    pthread_mutex_unlock(&R.lock);
    return what;
}

uint32_t dictation_reach_icon_side(void) { return 24; }

void dictation_reach_icon(const uint8_t *rgba, uint64_t len, uint32_t side) {
    if (side == 0 || side > 256 || len < (uint64_t)side * side * 4) return;
    pthread_mutex_lock(&R.lock);
    free(icon_px);
    icon_px = malloc((size_t)side * side * 4);
    if (icon_px) { memcpy(icon_px, rgba, (size_t)side * side * 4); R.side = side; }
    pthread_mutex_unlock(&R.lock);
    if (R.bar) tell('i');
}
void dictation_reach_menu(const uint8_t *lines, uint64_t len) { (void)lines; (void)len; }

uint64_t dictation_reach_front(void) { return R.hands ? (uint64_t)active(R.hands) : 0; }
uint64_t dictation_reach_front_name(uint8_t *to, uint64_t cap) {
    if (!R.hands) return 0;
    XClassHint c = { 0 };
    uint64_t n = 0;
    Window w = active(R.hands);
    if (w && XGetClassHint(R.hands, w, &c)) {
        if (c.res_class) { n = strlen(c.res_class); if (n > cap) n = 0; memcpy(to, c.res_class, n); XFree(c.res_class); }
        if (c.res_name) XFree(c.res_name);
    }
    return n;
}

static uint32_t next_char(const uint8_t **p, const uint8_t *end) {
    uint32_t c = *(*p)++;
    int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (more) c &= more == 3 ? 7 : more == 2 ? 15 : 31;
    while (more-- && *p < end) c = c << 6 | (*(*p)++ & 63);
    return c;
}
static KeySym sym_of(uint32_t c) { return c == '\n' ? XK_Return : c == '\t' ? XK_Tab : (c >= 0x20 && c < 0x7f) || (c >= 0xa0 && c <= 0xff) ? c : 0x1000000 | c; }

// Keys that nothing uses are given the characters for a moment, some at a time.
int32_t dictation_reach_write(const uint8_t *text, uint64_t len, uint64_t front) {
    Display *d = R.hands;
    if (len == 0) return REACH_DONE;
    if (!d || len > 1u << 20) return REACH_FAILED;
    Window w = active(d);
    if (!w) return REACH_NOWHERE;
    if (front && w != front) return REACH_MOVED;
    // Letters typed with Ctrl or Alt down are shortcuts: they are waited for, then let go.
    char now[32];
    for (int wait = 0; wait < 40; wait++) {
        bool any = false;
        XQueryKeymap(d, now);
        for (uint32_t k = 224; k < 232; k++) { KeyCode c = code_of(k); any |= (now[c / 8] >> (c % 8) & 1) != 0; }
        if (!any) break;
        usleep(10000);
    }
    R.deaf = now_ms() + 60000;
    for (uint32_t k = 224; k < 232; k++) { KeyCode c = code_of(k); if (now[c / 8] >> (c % 8) & 1) XTestFakeKeyEvent(d, c, False, 0); }
    int lo, hi, per;
    XDisplayKeycodes(d, &lo, &hi);
    KeySym *map = XGetKeyboardMapping(d, (KeyCode)lo, hi - lo + 1, &per);
    KeyCode spare[32];
    int n = 0;
    for (int c = hi; c >= lo && n < 32; c--) {
        bool none = true;
        for (int i = 0; i < per; i++) none &= map[(c - lo) * per + i] == NoSymbol;
        if (none) spare[n++] = (KeyCode)c;
    }
    XFree(map);
    if (n == 0) { R.deaf = 0; return REACH_FAILED; }
    const uint8_t *p = text, *end = text + len;
    while (p < end) {
        KeySym given[32];
        int used = 0;
        const uint8_t *q = p;
        // As many characters as there are keys for.
        while (q < end) {
            const uint8_t *was = q;
            KeySym s = sym_of(next_char(&q, end));
            int i = 0;
            while (i < used && given[i] != s) i++;
            if (i < used) continue;
            if (used == n) { q = was; break; }
            given[used++] = s;
        }
        for (int i = 0; i < used; i++) { KeySym two[2] = { given[i], given[i] }; XChangeKeyboardMapping(d, spare[i], 2, two, 1); }
        XSync(d, False);
        // The app in front learns of it by a message.
        usleep(30000);
        while (p < q) {
            KeySym s = sym_of(next_char(&p, end));
            for (int i = 0; i < used; i++) if (given[i] == s) {
                // Enter alone would send the message in a chat.
                if (s == XK_Return) XTestFakeKeyEvent(d, code_of(225), True, 0);
                XTestFakeKeyEvent(d, spare[i], True, 0);
                XTestFakeKeyEvent(d, spare[i], False, 0);
                if (s == XK_Return) XTestFakeKeyEvent(d, code_of(225), False, 0);
                break;
            }
        }
        XSync(d, False);
        // A key means what it means when the app reads it: a busy one is given time, before the keys are other characters.
        usleep(150000);
    }
    for (int i = 0; i < n; i++) { KeySym none[2] = { NoSymbol, NoSymbol }; XChangeKeyboardMapping(d, spare[i], 2, none, 1); }
    XSync(d, False);
    memset(R.down, 0, sizeof R.down);
    R.deaf = now_ms() + 40;
    return REACH_DONE;
}

uint32_t dictation_reach_scale(void) {
    const char *dpi = R.hands ? XGetDefault(R.hands, "Xft", "dpi") : NULL;
    double v = dpi ? atof(dpi) : 0;
    return v >= 96 && v <= 480 ? (uint32_t)(v * 1000 / 96) : 1000;
}

void dictation_reach_float(const uint8_t *rgba, uint64_t len, uint32_t w, uint32_t h, uint32_t touch, int32_t x, int32_t up) {
    if ((uint64_t)w * h * 4 > len) return;
    uint8_t *p = w && h ? malloc((size_t)w * h * 4) : NULL;
    if (p) memcpy(p, rgba, (size_t)w * h * 4);
    pthread_mutex_lock(&R.lock);
    uint8_t *old = R.picture;
    R.picture = p;
    R.w = w;
    R.h = h;
    R.right = x;
    R.up = up;
    R.touch = touch != 0;
    pthread_mutex_unlock(&R.lock);
    free(old);
    tell('f');
}

// X does not tell where an app has its cursor.
void dictation_reach_aim(uint32_t fresh) {
    Display *d = R.hands;
    Window w = d ? active(d) : 0, root, in;
    int x = 0, y = 0, px, py, a, b, rx, ry, rw, rh;
    unsigned width, height, edge, deep, keys_;
    if (fresh) R.aimed = false;
    if (!w || !XGetGeometry(d, w, &root, &a, &b, &width, &height, &edge, &deep)) return;
    XTranslateCoordinates(d, w, root, 0, 0, &x, &y, &in);
    bool inside = XQueryPointer(d, root, &root, &in, &px, &py, &a, &b, &keys_) && px >= x && py >= y && px < x + (int)width && py < y + (int)height;
    if (!inside) { px = x + (int)width / 2; py = y + (int)height / 2; }
    room(d, &rx, &ry, &rw, &rh);
    R.aim_x = px - rx - rw / 2;
    R.aim_up = ry + rh - py;
    R.aimed = true;
}
uint32_t dictation_reach_aimed(int32_t *x, int32_t *up) { *x = R.aim_x; *up = R.aim_up; return R.aimed; }

// The font of the app, then whatever the system has for what that one lacks.
static struct { uint8_t *file; uint64_t len; FT_Library lib; FT_Face face; } T;
void dictation_reach_font(const uint8_t *file, uint64_t len) {
    if (T.file || !(T.file = malloc(len))) return;
    memcpy(T.file, file, len);
    T.len = len;
}

static FT_Face other(uint32_t c) {
    // The last one found is nearly always right for the next letter.
    static FT_Face last;
    if (last && FT_Get_Char_Index(last, c)) return last;
    FcCharSet *set = FcCharSetCreate();
    FcCharSetAddChar(set, c);
    FcPattern *want = FcPatternCreate(), *got = NULL;
    FcPatternAddCharSet(want, FC_CHARSET, set);
    FcPatternAddBool(want, FC_SCALABLE, FcTrue);
    FcPatternAddInteger(want, FC_WEIGHT, FC_WEIGHT_MEDIUM);
    FcConfigSubstitute(NULL, want, FcMatchPattern);
    FcDefaultSubstitute(want);
    FcResult r;
    got = FcFontMatch(NULL, want, &r);
    FcChar8 *file = NULL;
    int at = 0;
    if (got && FcPatternGetString(got, FC_FILE, 0, &file) == FcResultMatch) {
        FcPatternGetInteger(got, FC_INDEX, 0, &at);
        if (last) FT_Done_Face(last);
        if (FT_New_Face(T.lib, (const char *)file, at, &last) != 0) last = NULL;
    }
    if (got) FcPatternDestroy(got);
    FcPatternDestroy(want);
    FcCharSetDestroy(set);
    return last;
}

uint64_t dictation_reach_text(const uint8_t *text, uint64_t len, float px, uint32_t weight, uint8_t *to, uint64_t cap) {
    (void)weight;
    if (!T.lib && FT_Init_FreeType(&T.lib) != 0) return 0;
    if (!T.face && (!T.file || FT_New_Memory_Face(T.lib, T.file, (FT_Long)T.len, 0, &T.face) != 0)) return 0;
    if (len == 0 || len > 8192 || px < 1) return 0;
    FT_Set_Char_Size(T.face, 0, (FT_F26Dot6)(px * 64), 72, 72);
    float up = ceilf((float)T.face->size->metrics.ascender / 64), rows = up + ceilf(-(float)T.face->size->metrics.descender / 64) + 1, wide = 0;
    uint32_t w = 0, h = (uint32_t)rows;
    // Once to measure, once to draw.
    for (int draw = 0; draw < 2; draw++) {
        float x = 1;
        if (draw) { w = (uint32_t)ceilf(wide) + 2; if ((uint64_t)w * h > cap) return 0; memset(to, 0, (size_t)w * h); }
        const uint8_t *p = text, *end = text + len;
        while (p < end) {
            // A run of letters that one font has.
            const uint8_t *from = p;
            FT_Face f = NULL;
            while (p < end) {
                const uint8_t *was = p;
                uint32_t c = next_char(&p, end);
                FT_Face g = c <= 0x20 && f ? f : FT_Get_Char_Index(T.face, c) ? T.face : other(c);
                if (!g) g = T.face;
                if (!f) f = g;
                if (g != f) { p = was; break; }
            }
            if (f != T.face) FT_Set_Char_Size(f, 0, (FT_F26Dot6)(px * 64), 72, 72);
            hb_font_t *font = hb_ft_font_create_referenced(f);
            hb_buffer_t *b = hb_buffer_create();
            hb_buffer_add_utf8(b, (const char *)from, (int)(p - from), 0, (int)(p - from));
            hb_buffer_guess_segment_properties(b);
            hb_shape(font, b, NULL, 0);
            unsigned n = 0;
            hb_glyph_info_t *g = hb_buffer_get_glyph_infos(b, &n);
            hb_glyph_position_t *at = hb_buffer_get_glyph_positions(b, &n);
            for (unsigned i = 0; i < n; i++) {
                float gx = x + (float)at[i].x_offset / 64;
                if (draw && FT_Load_Glyph(f, g[i].codepoint, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) == 0) {
                    FT_Outline_Translate(&f->glyph->outline, (FT_Pos)((gx - floorf(gx)) * 64), 0);
                    if (FT_Render_Glyph(f->glyph, FT_RENDER_MODE_NORMAL) == 0) {
                        FT_Bitmap *m = &f->glyph->bitmap;
                        int left = (int)floorf(gx) + f->glyph->bitmap_left, top = (int)up - f->glyph->bitmap_top - at[i].y_offset / 64;
                        for (int j = 0; j < (int)m->rows; j++) for (int k = 0; k < (int)m->width; k++) {
                            int X = left + k, Y = top + j;
                            if (X < 0 || Y < 0 || X >= (int)w || Y >= (int)h) continue;
                            uint8_t v = m->buffer[j * m->pitch + k], *o = &to[(size_t)Y * w + (size_t)X];
                            if (v > *o) *o = v;
                        }
                    }
                }
                x += (float)at[i].x_advance / 64;
            }
            hb_buffer_destroy(b);
            hb_font_destroy(font);
        }
        wide = x;
    }
    return (uint64_t)w << 32 | (uint64_t)up << 16 | h;
}

uint32_t dictation_reach_letter(uint32_t key) {
    KeyCode c = R.hands ? code_of(key) : 0;
    if (!c) return 0;
    XkbStateRec s = { 0 };
    XkbGetState(R.hands, XkbUseCoreKbd, &s);
    KeySym k = XkbKeycodeToKeysym(R.hands, c, s.group, 0);
    if (k >= 0x1000000) return (uint32_t)(k - 0x1000000);
    if ((k >= 0x20 && k < 0x7f) || (k >= 0xa0 && k <= 0xff)) return (uint32_t)k;
    // Cyrillic, Greek and the rest have numbers of their own.
    XKeyPressedEvent e = { .type = KeyPress, .display = R.hands, .keycode = c, .state = (unsigned)s.group << 13 };
    char u[8];
    KeySym got;
    return XLookupString(&e, u, sizeof u, &got, NULL) == 1 ? (uint8_t)u[0] : 0;
}

uint64_t dictation_reach_tongue(uint8_t *to, uint64_t cap) {
    const char *names[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
    for (int i = 0; i < 3; i++) {
        const char *v = getenv(names[i]);
        if (!v || !*v) continue;
        uint64_t n = 0;
        while (v[n] && v[n] != '.' && v[n] != '@' && n < cap) { to[n] = (uint8_t)(v[n] == '_' ? '-' : v[n]); n++; }
        return n;
    }
    return 0;
}

// A window put away is not told of here.
uint32_t dictation_reach_quits(void) { return 0; }
// Each desktop has its own way to say it.
uint32_t dictation_reach_calm(void) { return 0; }
uint32_t dictation_reach_seen(void) { return 1; }

int32_t dictation_reach_zone(void) { time_t t = time(NULL); struct tm l; localtime_r(&t, &l); return (int32_t)l.tm_gmtoff; }

uint32_t dictation_reach_boot(uint32_t set) {
    char dir[512], file[600], me[512];
    const char *home = getenv("XDG_CONFIG_HOME");
    if (home && *home) snprintf(dir, sizeof dir, "%s", home); else snprintf(dir, sizeof dir, "%s/.config", getenv("HOME") ? getenv("HOME") : "");
    if (set == 1) mkdir(dir, 0755);
    strncat(dir, "/autostart", sizeof dir - strlen(dir) - 1);
    snprintf(file, sizeof file, "%s/bloodtype.desktop", dir);
    if (set == 1) {
        ssize_t n = readlink("/proc/self/exe", me, sizeof me - 1);
        mkdir(dir, 0755);
        FILE *f = n > 0 ? fopen(file, "w") : NULL;
        if (f) { me[n] = 0; fprintf(f, "[Desktop Entry]\nType=Application\nName=Bloodtype\nExec=\"%s\" --quiet\n", me); fclose(f); }
    } else if (set == 0) unlink(file);
    return access(file, F_OK) == 0;
}

// X11 has no clipboard but the app that filled it: a tool that stays for that is asked.
void dictation_reach_copy(const uint8_t *text, uint64_t len) {
    static const char *tools[] = { "wl-copy", "xclip -selection clipboard", "xsel -ib" };
    for (int i = getenv("WAYLAND_DISPLAY") ? 0 : 1; i < 3; i++) {
        char line[128];
        snprintf(line, sizeof line, "%s 2>/dev/null", tools[i]);
        FILE *f = popen(line, "w");
        if (!f) continue;
        size_t n = fwrite(text, 1, len, f);
        if (pclose(f) == 0 && n == len) return;
    }
}

void dictation_reach_give_back(void) { malloc_trim(0); }
uint32_t dictation_reach_touched(void) { bool t = R.touched; R.touched = false; return t; }
uint32_t dictation_reach_typed(void) { uint64_t at = R.typed, now = now_ms(); return !at || now - at > UINT32_MAX ? UINT32_MAX : (uint32_t)(now - at); }

// X11 apps do not say what they hold. For trials, the file BLOODTYPE_FIELD stands for the place where the words are written.
static bool read_wanted;
void dictation_reach_follow(const uint8_t *text, uint64_t len) { (void)text; (void)len; read_wanted = false; }
void dictation_reach_reread(void) { read_wanted = getenv("BLOODTYPE_FIELD") != NULL; }
uint64_t dictation_reach_reading(uint8_t *to, uint64_t cap) {
    FILE *f = read_wanted ? fopen(getenv("BLOODTYPE_FIELD"), "rb") : NULL;
    read_wanted = false;
    if (!f) return 0;
    uint64_t n = fread(to, 1, cap, f);
    fclose(f);
    return n + 1;
}
uint32_t dictation_reach_follows(void) { return getenv("BLOODTYPE_FIELD") != NULL; }
void dictation_reach_unfollow(void) { read_wanted = false; }
uint32_t dictation_reach_allowed(uint32_t ask) { (void)ask; return 1; }
