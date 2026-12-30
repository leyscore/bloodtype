// macOS: an event tap, the menu bar, a panel that floats, and typed input. The person allows it all by one switch,
// Accessibility in Privacy & Security; it is asked for once keys are chosen, and taken up as soon as it is given.
#include "reach.h"
#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <Carbon/Carbon.h>
#import <CoreText/CoreText.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include <IOKit/hidsystem/IOLLEvent.h>
#include <fcntl.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <signal.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>

#define MOST 64u
// Marks what we type, so that our own tap lets it by.
#define OURS 0x44494354
// No key has it: "hold nothing".
#define NONE 254u

typedef struct { uint32_t what; uint64_t at; } Event;

static struct {
    pthread_mutex_t lock;
    Event ring[MOST];
    uint32_t from, count;
    CFMachPortRef tap;
    // The keys to hold, both 0 to be told all of them; which are down, and which presses were kept from the apps.
    uint32_t a, b;
    bool down[256], eaten[256];
    bool held, running, bar, touched, asked;
    // The tap no longer hears: the switch was turned off, or the system stopped it for good.
    volatile bool dead;
    // When the person typed last; 0: not yet.
    volatile uint64_t typed;
    int only;
    // The cursor of the app in front, in points from the top left of the first screen.
    CGPoint aim;
    bool aimed;
    uint32_t aims;
} R = { .lock = PTHREAD_MUTEX_INITIALIZER, .only = -1 };

static NSStatusItem *item;
static NSPanel *bubble, *air;
static CALayer *drop;
static NSString *const CALL = @"bloodtype.called";

static uint64_t now_ms(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1000000u; }

static void say(uint32_t what) {
    pthread_mutex_lock(&R.lock);
    if (R.count < MOST) R.ring[(R.from + R.count++) % MOST] = (Event){ what, now_ms() };
    pthread_mutex_unlock(&R.lock);
    // Ends the wait of the main thread.
    if (R.bar) @autoreleasepool {
        [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:7 data1:0 data2:0] atStart:NO];
    }
}

// USB numbers of the keys, by the number the Mac gives them.
static const struct { uint8_t mac, key; } places[] = {
    { 0, 4 }, { 1, 22 }, { 2, 7 }, { 3, 9 }, { 4, 11 }, { 5, 10 }, { 6, 29 }, { 7, 27 }, { 8, 6 }, { 9, 25 }, { 10, 100 }, { 11, 5 }, { 12, 20 }, { 13, 26 },
    { 14, 8 }, { 15, 21 }, { 16, 28 }, { 17, 23 }, { 18, 30 }, { 19, 31 }, { 20, 32 }, { 21, 33 }, { 22, 35 }, { 23, 34 }, { 24, 46 }, { 25, 38 }, { 26, 36 },
    { 27, 45 }, { 28, 37 }, { 29, 39 }, { 30, 48 }, { 31, 18 }, { 32, 24 }, { 33, 47 }, { 34, 12 }, { 35, 19 }, { 36, 40 }, { 37, 15 }, { 38, 13 }, { 39, 52 },
    { 40, 14 }, { 41, 51 }, { 42, 49 }, { 43, 54 }, { 44, 56 }, { 45, 17 }, { 46, 16 }, { 47, 55 }, { 48, 43 }, { 49, 44 }, { 50, 53 }, { 51, 42 }, { 53, 41 },
    { 54, 231 }, { 55, 227 }, { 56, 225 }, { 57, 57 }, { 58, 226 }, { 59, 224 }, { 60, 229 }, { 61, 230 }, { 62, 228 }, { 63, REACH_FN },
    { 122, 58 }, { 120, 59 }, { 99, 60 }, { 118, 61 }, { 96, 62 }, { 97, 63 }, { 98, 64 }, { 100, 65 }, { 101, 66 }, { 109, 67 }, { 103, 68 }, { 111, 69 },
    { 123, 80 }, { 124, 79 }, { 125, 81 }, { 126, 82 },
};
enum { PLACES = sizeof places / sizeof *places };
static bool iso(void) { return KBGetLayoutType(LMGetKbdType()) == kKeyboardISO; }
static uint32_t key_of(uint32_t mac) {
    // On keyboards sold in Europe the key beside 1 and the one beside the left Shift have each other's number.
    if ((mac == 10 || mac == 50) && iso()) return mac == 10 ? 53 : 100;
    for (int i = 0; i < PLACES; i++) if (places[i].mac == mac) return places[i].key;
    return 0;
}
static int mac_of(uint32_t key) {
    if ((key == 53 || key == 100) && iso()) return key == 53 ? 10 : 50;
    for (int i = 0; i < PLACES; i++) if (places[i].key == key) return places[i].mac;
    return -1;
}
// The bit that says this very key is down, the left one or the right one.
static uint64_t bit_of(uint32_t key) {
    switch (key) {
        case 224: return NX_DEVICELCTLKEYMASK; case 228: return NX_DEVICERCTLKEYMASK; case 225: return NX_DEVICELSHIFTKEYMASK; case 229: return NX_DEVICERSHIFTKEYMASK;
        case 226: return NX_DEVICELALTKEYMASK; case 230: return NX_DEVICERALTKEYMASK; case 227: return NX_DEVICELCMDKEYMASK; case 231: return NX_DEVICERCMDKEYMASK;
        case REACH_FN: return NX_SECONDARYFNMASK; case 57: return NX_ALPHASHIFTMASK;
    }
    return 0;
}
// The bit that says one of its kind is down.
static uint64_t kind_of(uint32_t key) {
    switch (key & 3) { case 0: return kCGEventFlagMaskControl; case 1: return kCGEventFlagMaskShift; case 2: return kCGEventFlagMaskAlternate; default: return kCGEventFlagMaskCommand; }
}
static bool modifier(uint32_t key) { return key >= 224 && key <= 231; }
// In a pair, a left key and a right one are the same: nobody looks for which Ctrl it was.
static bool is_down(uint32_t key) { return R.down[key] || (R.b && modifier(key) && R.down[key ^ 4]); }
static bool ours(uint32_t key) { return key && (key == R.a || key == R.b || (R.b && modifier(key) && ((key ^ 4) == R.a || (key ^ 4) == R.b))); }

// True: the apps are not told.
static bool heard(uint32_t k, bool down) {
    if (down && !ours(k)) R.typed = now_ms();
    if (!k) { R.touched |= down; if (down && R.held) say(REACH_OTHER); return false; }
    bool again = R.down[k] == down;
    R.down[k] = down;
    if (!R.a) {
        if (!again) say((down ? REACH_KEY_DOWN : REACH_KEY_UP) | k << 8);
        return false;
    }
    if (ours(k)) {
        bool all = is_down(R.a) && (!R.b || is_down(R.b));
        if (all != R.held) { R.held = all; say(all ? REACH_DOWN : REACH_UP); }
        if (modifier(k) || k == REACH_FN) return false;
        // F8 would play the music, the space of Ctrl and Space would be typed.
        if (down && !again) R.eaten[k] = all;
        bool eat = R.eaten[k];
        if (!down) R.eaten[k] = false;
        return eat;
    }
    if (!down) return false;
    R.touched = true;
    if (k == 41) say(REACH_ESCAPE); else if (R.held) say(REACH_OTHER);
    return false;
}

// Those that were let go without a word: while a password was typed, or under another app's hand.
static void let_go(uint64_t flags, uint32_t but) {
    for (uint32_t m = 224; m <= 231; m++) if (m != but && R.down[m] && !(flags & kind_of(m))) heard(m, false);
}

// In the window's process, which reads the keyboard itself besides being told: one event that goes missing would leave it
// listening for ever. A release is believed only for a key that was read as down before.
static void look(void) {
    static bool seen[256], escape;
    if (!R.a || R.a == NONE) { memset(seen, 0, sizeof seen); escape = true; return; }
    const CGEventSourceStateID all = kCGEventSourceStateCombinedSessionState;
    uint64_t flags = CGEventSourceFlagsState(all);
    bool front = NSApp.isActive;
    uint32_t keys[4] = { R.a, R.b, R.b && modifier(R.a) ? R.a ^ 4 : 0, modifier(R.b) ? R.b ^ 4 : 0 };
    for (int i = 0; i < 4; i++) {
        uint32_t k = keys[i];
        if (!k || k == NONE) continue;
        int mac = mac_of(k);
        bool down = bit_of(k) ? (flags & bit_of(k)) != 0 : mac >= 0 && CGEventSourceKeyState(all, (CGKeyCode)mac);
        // What is read may not say which side it is: then it is enough for a key we were told of.
        bool gone = modifier(k) ? !(flags & kind_of(k)) : !down;
        down |= !gone && R.down[k];
        if (down && (front || R.down[k])) { seen[k] = true; if (!R.down[k]) heard(k, true); }
        else if (gone && seen[k]) { seen[k] = false; if (R.down[k]) heard(k, false); }
    }
    bool now = CGEventSourceKeyState(all, kVK_Escape);
    if (now && !escape && !R.down[41]) heard(41, true);
    if (!now && escape && R.down[41]) heard(41, false);
    escape = now;
}

static CGEventRef on_event(CGEventTapProxy proxy, CGEventType type, CGEventRef e, void *unused) {
    (void)proxy; (void)unused;
    // The system stops a tap it finds slow, and while a password is typed.
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
        // Once it is no longer allowed, holding on to it would keep the keyboard from every app.
        if (AXIsProcessTrusted()) CGEventTapEnable(R.tap, true);
        else { R.dead = true; say(REACH_ACCESS); }
        memset(R.down, 0, sizeof R.down);
        if (R.held) { R.held = false; say(REACH_UP); }
        return e;
    }
    if (CGEventGetIntegerValueField(e, kCGEventSourceUserData) == OURS) return e;
    uint32_t k = key_of((uint32_t)CGEventGetIntegerValueField(e, kCGKeyboardEventKeycode));
    let_go(CGEventGetFlags(e), k);
    bool down = type == kCGEventFlagsChanged ? (CGEventGetFlags(e) & bit_of(k)) != 0 : type == kCGEventKeyDown;
    return heard(k, down) ? NULL : e;
}

static void *listen_keys(void *unused) {
    (void)unused;
    CFRunLoopSourceRef from = CFMachPortCreateRunLoopSource(NULL, R.tap, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), from, kCFRunLoopCommonModes);
    CFRelease(from);
    CFRunLoopRun();
    return NULL;
}
// The tap, once it is allowed.
static bool tap(void) {
    if (R.tap && !R.dead) return true;
    if (R.tap) {
        // Its thread ends with it.
        CFMachPortInvalidate(R.tap);
        CFRelease(R.tap);
        R.tap = NULL;
        memset(R.down, 0, sizeof R.down);
        if (R.held) { R.held = false; say(REACH_UP); }
    }
    R.dead = false;
    if (!AXIsProcessTrusted()) return false;
    CGEventMask mask = CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventKeyUp) | CGEventMaskBit(kCGEventFlagsChanged);
    R.tap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault, mask, on_event, NULL);
    pthread_t t;
    if (R.tap && pthread_create(&t, NULL, listen_keys, NULL) == 0) pthread_detach(t);
    if (R.tap) say(REACH_ACCESS);
    return R.tap != NULL;
}
// Whether what was allowed still is: a tap that was cut says nothing by itself.
static void check(void) { if (R.tap && !R.dead && (!AXIsProcessTrusted() || !CGEventTapIsEnabled(R.tap))) { R.dead = true; say(REACH_ACCESS); } }

@interface BloodtypeBar : NSObject <NSApplicationDelegate>
@end
@implementation BloodtypeBar
- (void)chosen:(NSMenuItem *)line { say(REACH_MENU | (uint32_t)line.tag << 8); }
- (void)called:(NSNotification *)unused { (void)unused; say(REACH_CALLED); }
// The switch moved, or the Mac woke up. What is asked right then may still get the old answer.
- (void)access:(NSNotification *)unused { (void)unused; [self performSelector:@selector(look) withObject:nil afterDelay:0.5]; }
- (void)look { check(); }
- (BOOL)applicationShouldHandleReopen:(NSApplication *)app hasVisibleWindows:(BOOL)any { (void)app; (void)any; say(REACH_CALLED); return NO; }
@end
static BloodtypeBar *bar;

@interface BloodtypeBubble : NSView
@end
@implementation BloodtypeBubble
- (BOOL)acceptsFirstMouse:(NSEvent *)e { (void)e; return YES; }
- (void)mouseUp:(NSEvent *)e {
    CGFloat x = [self convertPoint:e.locationInWindow fromView:nil].x * self.window.backingScaleFactor;
    say(REACH_CLICK | (uint32_t)(x < 0 ? 0 : x > 65535 ? 65535 : x) << 8);
}
@end

// The window's process takes its events itself and gives those of the keyboard to nobody else: a monitor of AppKit, which
// waits for `sendEvent:`, would never be told. So they are read as they come out of the queue.
typedef NSEvent *(*NextEvent)(id, SEL, NSEventMask, NSDate *, NSRunLoopMode, BOOL);
static NextEvent next_event;
static bool typed(NSEvent *e) {
    if (!R.running || (e.type != NSEventTypeKeyDown && e.type != NSEventTypeKeyUp && e.type != NSEventTypeFlagsChanged)) return false;
    uint32_t k = key_of(e.keyCode);
    let_go((uint64_t)e.modifierFlags, k);
    bool down = e.type == NSEventTypeFlagsChanged ? ((uint64_t)e.modifierFlags & bit_of(k)) != 0 : e.type == NSEventTypeKeyDown;
    return heard(k, down);
}
static NSEvent *next_read(id app, SEL name, NSEventMask mask, NSDate *until, NSRunLoopMode mode, BOOL take) {
    NSEvent *e;
    do e = next_event(app, name, mask, until, mode, take); while (e && take && typed(e));
    return e;
}
static void read_events(void) {
    if (next_event) return;
    Method m = class_getInstanceMethod(NSApplication.class, @selector(nextEventMatchingMask:untilDate:inMode:dequeue:));
    next_event = (NextEvent)method_getImplementation(m);
    method_setImplementation(m, (IMP)next_read);
}

// The window is a process of its own. Closed, it leaves alone and the keys still answer; quit, from the Dock, its menu or the
// system, all of Bloodtype leaves. Both end the same way for the window: what was asked is seen here.
static bool quits;
static NSApplicationTerminateReply (*should_quit)(id, SEL, NSApplication *);
static NSApplicationTerminateReply quit_asked(id me, SEL name, NSApplication *app) { quits = true; return should_quit(me, name, app); }
static void (*quit_line)(id, SEL, id);
static void quit_chosen(id me, SEL name, id from) { quits = true; quit_line(me, name, from); }
// The menus come from the toolkit, in English.
static void in_french(NSMenu *menu) {
    NSDictionary<NSString *, NSString *> *words = @{
        @"Hide Bloodtype": @"Masquer Bloodtype", @"Hide Others": @"Masquer les autres", @"Show All": @"Tout afficher", @"Quit Bloodtype": @"Quitter Bloodtype",
        @"Edit": @"Édition", @"Undo": @"Annuler", @"Redo": @"Rétablir", @"Cut": @"Couper", @"Copy": @"Copier", @"Paste": @"Coller", @"Select All": @"Tout sélectionner",
        @"View": @"Présentation", @"Enter Full Screen": @"Activer le mode plein écran", @"Window": @"Fenêtre", @"Minimize": @"Placer dans le Dock", @"Zoom": @"Réduire/Agrandir", @"Close": @"Fermer",
    };
    if (words[menu.title]) menu.title = words[menu.title];
    for (NSMenuItem *i in menu.itemArray) {
        if (words[i.title]) i.title = words[i.title];
        if (i.submenu) in_french(i.submenu);
    }
}
static void see_quit(void) {
    if (should_quit) return;
    Class c = NSClassFromString(@"UiAppDelegate");
    Method a = class_getInstanceMethod(c, @selector(applicationShouldTerminate:)), b = class_getInstanceMethod(c, NSSelectorFromString(@"cmdQuit:"));
    if (!a || !b) return;
    should_quit = (typeof(should_quit))method_setImplementation(a, (IMP)quit_asked);
    quit_line = (typeof(quit_line))method_setImplementation(b, (IMP)quit_chosen);
    // The menu says both, once it is there.
    __block id seen = [NSNotificationCenter.defaultCenter addObserverForName:NSWindowDidBecomeKeyNotification object:nil queue:nil usingBlock:^(NSNotification *n) {
        (void)n;
        NSMenu *app = NSApp.mainMenu.itemArray.firstObject.submenu;
        bool french = [NSLocale.preferredLanguages.firstObject hasPrefix:@"fr"];
        if (french) in_french(NSApp.mainMenu);
        for (NSMenuItem *i in app.itemArray) {
            if (![i.keyEquivalent isEqualToString:@"q"]) continue;
            [app insertItemWithTitle:french ? @"Garder seulement dans la barre de menus" : @"Keep Only in Menu Bar" action:@selector(performClose:) keyEquivalent:@"" atIndex:[app indexOfItem:i]];
            [NSNotificationCenter.defaultCenter removeObserver:seen];
            seen = nil;
            return;
        }
    }];
}
uint32_t dictation_reach_quits(void) { return quits; }
uint32_t dictation_reach_calm(void) { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }

int32_t dictation_reach_start(uint32_t with_bar) {
    if (R.running) return REACH_DONE;
    @autoreleasepool {
        if (!with_bar) {
            // The window's own process: only what is typed in it, which needs no permission.
            [NSApplication sharedApplication];
            read_events();
            see_quit();
            R.running = true;
            return REACH_DONE;
        }
        // One at a time: the other is told that it was called.
        NSString *lock = [NSTemporaryDirectory() stringByAppendingPathComponent:@"bloodtype.lock"];
        R.only = open(lock.fileSystemRepresentation, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
        if (R.only >= 0 && flock(R.only, LOCK_EX | LOCK_NB) != 0) {
            close(R.only);
            [NSDistributedNotificationCenter.defaultCenter postNotificationName:CALL object:nil userInfo:nil deliverImmediately:YES];
            return REACH_ALREADY;
        }
        [NSApplication sharedApplication];
        // No icon in the Dock.
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        bar = [BloodtypeBar new];
        NSApp.delegate = bar;
        [NSApp finishLaunching];
        [NSDistributedNotificationCenter.defaultCenter addObserver:bar selector:@selector(called:) name:CALL object:nil suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
        [NSDistributedNotificationCenter.defaultCenter addObserver:bar selector:@selector(access:) name:@"com.apple.accessibility.api" object:nil suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
        [NSWorkspace.sharedWorkspace.notificationCenter addObserver:bar selector:@selector(access:) name:NSWorkspaceDidWakeNotification object:nil];
        item = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
        R.a = R.b = NONE;
        R.bar = R.running = true;
        tap();
    }
    return REACH_DONE;
}

static void settled(void);
void dictation_reach_stop(void) {
    if (!R.running) return;
    dictation_reach_unfollow();
    // What was asked of Chrome is taken back before leaving.
    settled();
    if (R.tap) CGEventTapEnable(R.tap, false);
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:bar];
    if (item) { [NSStatusBar.systemStatusBar removeStatusItem:item]; item = nil; }
    [bubble orderOut:nil];
    R.running = false;
}

void dictation_reach_keys(uint32_t a, uint32_t b) {
    R.a = a;
    R.b = b;
    R.held = false;
    if (!R.bar || a == NONE || a == 0) return;
    // Asked once; the system shows the way to the switch.
    if (!tap() && !R.asked) { R.asked = true; AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)@{ (__bridge id)kAXTrustedCheckOptionPrompt: @YES }); }
}

uint32_t dictation_reach_allowed(uint32_t ask) {
    if (ask) @autoreleasepool { [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility"]]; }
    return R.bar ? R.tap && !R.dead : AXIsProcessTrusted();
}

static bool take(uint32_t *what, uint64_t *at) {
    pthread_mutex_lock(&R.lock);
    bool any = R.count > 0;
    if (any) { *what = R.ring[R.from].what; *at = R.ring[R.from].at; R.from = (R.from + 1) % MOST; R.count--; }
    pthread_mutex_unlock(&R.lock);
    return any;
}

// On the main thread: it runs the app's events while it waits.
uint32_t dictation_reach_next(uint32_t ms, uint64_t *at) {
    uint32_t what = 0;
    uint64_t until = now_ms() + ms;
    if (!R.bar && R.running) look();
    while (!take(&what, at)) @autoreleasepool {
        uint64_t now = now_ms(), left = now < until ? until - now : 0;
        // The window's process has its own loop.
        if (!R.bar) { if (!left) { *at = now; break; } usleep(1000); continue; }
        // Until it is allowed, it looks every second whether it is.
        if (!tap()) { if (left > 1000) left = 1000; }
        else if (left > 30000) { check(); left = 30000; }
        NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:(double)left / 1000.0] inMode:NSDefaultRunLoopMode dequeue:YES];
        if (e) [NSApp sendEvent:e];
        else if (now_ms() >= until) { *at = now_ms(); break; }
    }
    return what;
}

static CGImageRef picture(const uint8_t *rgba, uint32_t w, uint32_t h, bool multiplied) {
    CFDataRef d = CFDataCreate(NULL, rgba, (CFIndex)w * h * 4);
    CGDataProviderRef from = CGDataProviderCreateWithCFData(d);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGBitmapInfo how = (CGBitmapInfo)(multiplied ? kCGImageAlphaPremultipliedLast : kCGImageAlphaLast) | kCGBitmapByteOrder32Big;
    CGImageRef i = CGImageCreate(w, h, 8, 32, (size_t)w * 4, space, how, from, NULL, true, kCGRenderingIntentDefault);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(from);
    CFRelease(d);
    return i;
}

static bool black(const uint8_t *rgba, uint64_t len) {
    for (uint64_t i = 0; i + 3 < len; i += 4) if (rgba[i] | rgba[i + 1] | rgba[i + 2]) return false;
    return true;
}
uint32_t dictation_reach_icon_side(void) { return 36; }

void dictation_reach_icon(const uint8_t *rgba, uint64_t len, uint32_t side) {
    if (!item || (uint64_t)side * side * 4 > len) return;
    @autoreleasepool {
        CGImageRef i = picture(rgba, side, side, false);
        if (!i) return;
        NSImage *drop = [[NSImage alloc] initWithCGImage:i size:NSMakeSize(18, 18)];
        // Black, it takes the colour of the bar, as the others there do.
        drop.template = black(rgba, len);
        item.button.image = drop;
        CGImageRelease(i);
    }
}

void dictation_reach_menu(const uint8_t *lines, uint64_t len) {
    if (!item) return;
    @autoreleasepool {
        NSString *all = [[NSString alloc] initWithBytes:lines length:len encoding:NSUTF8StringEncoding];
        NSMenu *menu = [NSMenu new];
        menu.autoenablesItems = NO;
        NSInteger n = 0;
        for (NSString *line in [all componentsSeparatedByString:@"\n"]) {
            // The first one is the name of the app.
            if (n == 0) item.button.toolTip = line;
            else if (!line.length) [menu addItem:NSMenuItem.separatorItem];
            else {
                bool off = [line hasPrefix:@"-"];
                NSMenuItem *i = [menu addItemWithTitle:off ? [line substringFromIndex:1] : line action:@selector(chosen:) keyEquivalent:@""];
                i.target = bar;
                i.tag = n;
                i.enabled = !off;
            }
            n++;
        }
        item.menu = menu;
    }
}

uint64_t dictation_reach_front(void) {
    @autoreleasepool {
        NSRunningApplication *a = NSWorkspace.sharedWorkspace.frontmostApplication;
        return a ? (uint64_t)a.processIdentifier : 0;
    }
}
uint64_t dictation_reach_front_name(uint8_t *to, uint64_t cap) {
    @autoreleasepool {
        NSData *d = [NSWorkspace.sharedWorkspace.frontmostApplication.localizedName dataUsingEncoding:NSUTF8StringEncoding];
        if (!d || d.length > cap) return 0;
        memcpy(to, d.bytes, d.length);
        return d.length;
    }
}

static void press(CGEventSourceRef from, CGKeyCode code, const UniChar *u, UniCharCount n, CGEventFlags flags) {
    for (int down = 1; down >= 0; down--) {
        CGEventRef e = CGEventCreateKeyboardEvent(from, code, down);
        if (!e) return;
        // What the person holds must not make a shortcut of it.
        CGEventSetFlags(e, flags);
        CGEventSetIntegerValueField(e, kCGEventSourceUserData, OURS);
        if (n) CGEventKeyboardSetUnicodeString(e, n, u);
        CGEventPost(kCGSessionEventTap, e);
        CFRelease(e);
    }
}

int32_t dictation_reach_write(const uint8_t *text, uint64_t len, uint64_t front) {
    if (len == 0) return REACH_DONE;
    if (len > 1u << 20) return REACH_FAILED;
    if (!AXIsProcessTrusted()) return REACH_NOT_ALLOWED;
    uint64_t now = dictation_reach_front();
    if (!now) return REACH_NOWHERE;
    if (front && front != now) return REACH_MOVED;
    // A password is being typed.
    if (IsSecureEventInputEnabled()) return REACH_LOCKED;
    @autoreleasepool {
        NSString *s = [[NSString alloc] initWithBytes:text length:len encoding:NSUTF8StringEncoding];
        CGEventSourceRef from = s ? CGEventSourceCreate(kCGEventSourceStatePrivate) : NULL;
        if (!from) return REACH_FAILED;
        // One character at a time: the apps made with Chromium drop the end of longer ones.
        [s enumerateSubstringsInRange:NSMakeRange(0, s.length) options:NSStringEnumerationByComposedCharacterSequences usingBlock:^(NSString *c, NSRange a, NSRange b, BOOL *stop) {
            (void)a; (void)b; (void)stop;
            UniChar u[32];
            NSUInteger n = MIN(c.length, (NSUInteger)32);
            [c getCharacters:u range:NSMakeRange(0, n)];
            // Enter alone would send the message in a chat.
            if ([c isEqualToString:@"\n"] || [c isEqualToString:@"\r\n"]) press(from, kVK_Return, NULL, 0, kCGEventFlagMaskShift);
            else press(from, 0, u, n, 0);
            usleep(1000);
        }];
        CFRelease(from);
    }
    return REACH_DONE;
}

void dictation_reach_give_back(void) { malloc_zone_pressure_relief(NULL, 0); }
uint32_t dictation_reach_touched(void) { bool t = R.touched; R.touched = false; return t; }
uint32_t dictation_reach_typed(void) { uint64_t at = R.typed, now = now_ms(); return !at || now - at > UINT32_MAX ? UINT32_MAX : (uint32_t)(now - at); }

uint32_t dictation_reach_scale(void) { NSScreen *s = NSScreen.mainScreen; return s ? (uint32_t)(s.backingScaleFactor * 1000) : 2000; }

static NSPanel *floating(NSView *inside) {
    NSPanel *p = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, 10, 10) styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
    p.level = NSStatusWindowLevel;
    p.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorStationary | NSWindowCollectionBehaviorIgnoresCycle;
    p.opaque = NO;
    p.backgroundColor = NSColor.clearColor;
    p.hasShadow = NO;
    p.hidesOnDeactivate = NO;
    // It goes at once: faded by the system, the drop would be seen twice as it leaves.
    p.animationBehavior = NSWindowAnimationBehaviorNone;
    p.releasedWhenClosed = NO;
    p.contentView = inside;
    p.contentView.wantsLayer = YES;
    return p;
}

static id asked(AXUIElementRef of, CFStringRef what) {
    CFTypeRef v = NULL;
    return AXUIElementCopyAttributeValue(of, what, &v) == kAXErrorSuccess ? CFBridgingRelease(v) : nil;
}
static bool rect_of(id v, CGRect *to) { return v && CFGetTypeID((__bridge CFTypeRef)v) == AXValueGetTypeID() && AXValueGetValue((__bridge AXValueRef)v, kAXValueTypeCGRect, to) && to->size.height > 0 && (to->origin.x != 0 || to->origin.y != 0); }
static bool box_of(id of, CGRect *to) {
    id at = of ? asked((__bridge AXUIElementRef)of, kAXPositionAttribute) : nil, size = of ? asked((__bridge AXUIElementRef)of, kAXSizeAttribute) : nil;
    return at && size && AXValueGetValue((__bridge AXValueRef)at, kAXValueTypeCGPoint, &to->origin) && AXValueGetValue((__bridge AXValueRef)size, kAXValueTypeCGSize, &to->size) && to->size.width > 0 && to->size.height > 0;
}
static bool letters_at(AXUIElementRef e, CFIndex from, CFIndex many, CGRect *to) {
    if (from < 0) return false;
    CFRange range = CFRangeMake(from, many);
    AXValueRef a = AXValueCreate(kAXValueTypeCFRange, &range);
    CFTypeRef v = NULL;
    bool ok = AXUIElementCopyParameterizedAttributeValue(e, kAXBoundsForRangeParameterizedAttribute, a, &v) == kAXErrorSuccess && rect_of(CFBridgingRelease(v), to);
    CFRelease(a);
    return ok;
}
static bool ends_line(AXUIElementRef e, CFIndex at) {
    CFRange range = CFRangeMake(at, 1);
    AXValueRef a = AXValueCreate(kAXValueTypeCFRange, &range);
    CFTypeRef v = NULL;
    AXError err = AXUIElementCopyParameterizedAttributeValue(e, kAXStringForRangeParameterizedAttribute, a, &v);
    CFRelease(a);
    id s = err == kAXErrorSuccess ? CFBridgingRelease(v) : nil;
    return [s isKindOfClass:NSString.class] && [s rangeOfCharacterFromSet:NSCharacterSet.newlineCharacterSet].location != NSNotFound;
}
static bool caret_of(AXUIElementRef e, CGPoint *to) {
    CGRect r = CGRectZero, box = CGRectZero, line = CGRectZero;
    CFTypeRef v = NULL;
    // The pages of Safari and of Chrome say it their own way.
    id marks = asked(e, CFSTR("AXSelectedTextMarkerRange"));
    if (marks && AXUIElementCopyParameterizedAttributeValue(e, CFSTR("AXBoundsForTextMarkerRange"), (__bridge CFTypeRef)marks, &v) == kAXErrorSuccess && rect_of(CFBridgingRelease(v), &r)) { *to = CGPointMake(CGRectGetMaxX(r), CGRectGetMidY(r)); return true; }
    id range = asked(e, kAXSelectedTextRangeAttribute);
    CFRange at;
    if (!range || CFGetTypeID((__bridge CFTypeRef)range) != AXValueGetTypeID() || !AXValueGetValue((__bridge AXValueRef)range, kAXValueTypeCFRange, &at)) return false;
    // The box of a letter is right; that of a place without letters may be missing, or one line too high as in TextEdit.
    bool before = letters_at(e, at.location - 1, 1, &r);
    if (before && !ends_line(e, at.location - 1)) { *to = CGPointMake(CGRectGetMaxX(r), CGRectGetMidY(r)); return true; }
    line = r;
    if (letters_at(e, at.location, 1, &r) && !ends_line(e, at.location)) { *to = CGPointMake(CGRectGetMinX(r), CGRectGetMidY(r)); return true; }
    bool place = letters_at(e, at.location, 0, &r), framed = box_of((__bridge id)e, &box);
    // An empty line, under the one that ends before it.
    if (before && (place || framed)) { *to = CGPointMake(place ? CGRectGetMinX(r) : CGRectGetMinX(box), CGRectGetMidY(line) + line.size.height); return true; }
    if (!place) return false;
    *to = CGPointMake(CGRectGetMinX(r), CGRectGetMidY(r));
    // Nothing is written yet: the first line, that is inside the box of the text.
    if (framed && box.size.height >= r.size.height) to->y = fmax(to->y, CGRectGetMinY(box) + r.size.height / 2);
    return true;
}

// What was written, looked at again. `turn`, `read` and `fresh` are under the lock; the others belong to the queue.
static struct { dispatch_queue_t line; uint32_t turn; NSData *read; bool fresh; id field; CFIndex from, len, rest; pid_t woken; } F;
static bool still(uint32_t turn) { pthread_mutex_lock(&R.lock); bool ok = F.turn == turn; pthread_mutex_unlock(&R.lock); return ok; }
static NSString *letters(AXUIElementRef e, CFIndex from, CFIndex many) {
    CFRange range = CFRangeMake(from, many);
    AXValueRef a = AXValueCreate(kAXValueTypeCFRange, &range);
    CFTypeRef v = NULL;
    AXError err = AXUIElementCopyParameterizedAttributeValue(e, kAXStringForRangeParameterizedAttribute, a, &v);
    CFRelease(a);
    id s = err == kAXErrorSuccess ? CFBridgingRelease(v) : nil;
    return [s isKindOfClass:NSString.class] ? s : nil;
}
static CFIndex letters_in(AXUIElementRef e) { id n = asked(e, kAXNumberOfCharactersAttribute); return [n isKindOfClass:NSNumber.class] ? [n longValue] : -1; }
// Editors change some marks by themselves.
static NSString *even(NSString *s) {
    s = [s stringByReplacingOccurrencesOfString:@"\u00a0" withString:@" "];
    s = [s stringByReplacingOccurrencesOfString:@"\u202f" withString:@" "];
    return [s stringByReplacingOccurrencesOfString:@"\u2019" withString:@"'"];
}
static bool found(AXUIElementRef app, NSString *text) {
    if (IsSecureEventInputEnabled()) return false;
    id focus = asked(app, kAXFocusedUIElementAttribute);
    if (!focus) return false;
    AXUIElementRef e = (__bridge AXUIElementRef)focus;
    AXUIElementSetMessagingTimeout(e, 0.3f);
    if ([asked(e, kAXSubroleAttribute) isEqual:(__bridge id)kAXSecureTextFieldSubrole]) return false;
    id range = asked(e, kAXSelectedTextRangeAttribute);
    CFRange at;
    if (!range || CFGetTypeID((__bridge CFTypeRef)range) != AXValueGetTypeID() || !AXValueGetValue((__bridge AXValueRef)range, kAXValueTypeCFRange, &at)) return false;
    CFIndex len = (CFIndex)text.length, all = letters_in(e);
    if (at.length || at.location < len || all < at.location) return false;
    NSString *there = letters(e, at.location - len, len);
    if (!there || ![even(there) isEqualToString:even(text)]) return false;
    F.field = focus;
    F.from = at.location - len;
    F.len = len;
    F.rest = all - at.location;
    return true;
}
// Chrome and those made from it hide what is written from every app, until one says that it reads for somebody. That is taken back
// as soon as the following ends, unless another app, a screen reader, had said it before.
static bool chromes(pid_t app) {
    NSString *name = [NSRunningApplication runningApplicationWithProcessIdentifier:app].bundleIdentifier;
    for (NSString *one in @[ @"com.google.Chrome", @"org.chromium.Chromium", @"com.brave.Browser", @"com.microsoft.edgemac", @"com.vivaldi.Vivaldi", @"com.operasoftware.Opera", @"company.thebrowser." ]) if ([name hasPrefix:one]) return true;
    return false;
}
static void sleep_again(void) {
    if (!F.woken) return;
    AXUIElementRef a = AXUIElementCreateApplication(F.woken);
    AXUIElementSetMessagingTimeout(a, 0.3f);
    AXUIElementSetAttributeValue(a, CFSTR("AXEnhancedUserInterface"), kCFBooleanFalse);
    CFRelease(a);
    F.woken = 0;
}
// The system may end this app without `stop`: as the person signs out, or with a signal.
void dictation_reach_unfollow(void);
static void settled(void);
static void caught(int unused) { (void)unused; }
static void see_end(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationWillTerminateNotification object:nil queue:nil usingBlock:^(NSNotification *n) { (void)n; dictation_reach_unfollow(); settled(); }];
        static dispatch_source_t told;
        told = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0));
        dispatch_source_set_event_handler(told, ^{ dictation_reach_unfollow(); settled(); signal(SIGTERM, SIG_DFL); kill(getpid(), SIGTERM); });
        dispatch_resume(told);
        // Not SIG_IGN, which the programs that this one starts would keep.
        signal(SIGTERM, caught);
    });
}
static void wake(AXUIElementRef a, pid_t app) {
    if (F.woken == app) return;
    id on = asked(a, CFSTR("AXEnhancedUserInterface"));
    if ([on isKindOfClass:NSNumber.class] && [on boolValue]) return;
    // It may answer with an error and do it all the same.
    see_end();
    AXUIElementSetAttributeValue(a, CFSTR("AXEnhancedUserInterface"), kCFBooleanTrue);
    F.woken = app;
}
void dictation_reach_follow(const uint8_t *text, uint64_t len) {
    pid_t app = (pid_t)dictation_reach_front();
    pthread_mutex_lock(&R.lock);
    uint32_t turn = ++F.turn;
    F.read = nil;
    F.fresh = false;
    pthread_mutex_unlock(&R.lock);
    if (!app || !len || len > 32768 || !AXIsProcessTrusted()) return;
    if (!F.line) F.line = dispatch_queue_create("bloodtype.follow", DISPATCH_QUEUE_SERIAL);
    NSString *s = [[NSString alloc] initWithBytes:text length:len encoding:NSUTF8StringEncoding];
    if (!s) return;
    dispatch_async(F.line, ^{
        @autoreleasepool {
            F.field = nil;
            if (F.woken != app) sleep_again();
            bool chrome = chromes(app);
            AXUIElementRef a = AXUIElementCreateApplication(app);
            AXUIElementSetMessagingTimeout(a, 0.3f);
            // The app takes a moment to have written it all.
            static const useconds_t waits[] = { 150000, 250000, 500000, 900000, 1200000, 1500000 };
            for (int i = 0; i < (chrome ? 6 : 4); i++) {
                usleep(waits[i]);
                if (!still(turn) || found(a, s)) break;
                // The apps made with Electron say what they hold only once they are asked to.
                if (i == 0 && chrome) wake(a, app);
                else if (i == 0) AXUIElementSetAttributeValue(a, CFSTR("AXManualAccessibility"), kCFBooleanTrue);
            }
            if (!F.field) sleep_again();
            CFRelease(a);
        }
    });
}
void dictation_reach_reread(void) {
    if (!F.line) return;
    pthread_mutex_lock(&R.lock);
    uint32_t turn = F.turn;
    pthread_mutex_unlock(&R.lock);
    dispatch_async(F.line, ^{
        @autoreleasepool {
            if (!F.field || !still(turn) || IsSecureEventInputEnabled()) return;
            AXUIElementRef e = (__bridge AXUIElementRef)F.field;
            CFIndex all = letters_in(e), many = all - F.rest - F.from;
            if (all < 0) return;
            if (many > F.len + 64) many = F.len + 64;
            NSString *s = many > 0 ? letters(e, F.from, many) : @"";
            if (!s) return;
            pthread_mutex_lock(&R.lock);
            if (F.turn == turn) { F.read = [s dataUsingEncoding:NSUTF8StringEncoding]; F.fresh = true; }
            pthread_mutex_unlock(&R.lock);
        }
    });
}
uint64_t dictation_reach_reading(uint8_t *to, uint64_t cap) {
    uint64_t got = 0;
    pthread_mutex_lock(&R.lock);
    if (F.fresh && F.read.length <= cap) { memcpy(to, F.read.bytes, F.read.length); got = F.read.length + 1; }
    F.fresh = false;
    F.read = nil;
    pthread_mutex_unlock(&R.lock);
    return got;
}
uint32_t dictation_reach_follows(void) { return 1; }
void dictation_reach_unfollow(void) {
    pthread_mutex_lock(&R.lock);
    F.turn++;
    F.read = nil;
    F.fresh = false;
    pthread_mutex_unlock(&R.lock);
    if (F.line) dispatch_async(F.line, ^{ @autoreleasepool { F.field = nil; sleep_again(); } });
}

static void settled(void) { if (F.line) { dispatch_group_t g = dispatch_group_create(); dispatch_group_async(g, F.line, ^{}); dispatch_group_wait(g, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC)); } }

void dictation_reach_aim(uint32_t fresh) {
    pid_t app = (pid_t)dictation_reach_front();
    pthread_mutex_lock(&R.lock);
    uint32_t turn = ++R.aims;
    if (fresh) R.aimed = false;
    pthread_mutex_unlock(&R.lock);
    if (!app || !AXIsProcessTrusted()) return;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            AXUIElementRef a = AXUIElementCreateApplication(app);
            AXUIElementSetMessagingTimeout(a, 0.3f);
            id focus = asked(a, kAXFocusedUIElementAttribute);
            CGPoint to;
            CGRect box;
            bool ok = focus && caret_of((__bridge AXUIElementRef)focus, &to);
            if (!ok && (box_of(focus, &box) || box_of(asked(a, kAXFocusedWindowAttribute), &box))) {
                CGEventRef e = CGEventCreate(NULL);
                to = e ? CGEventGetLocation(e) : CGPointZero;
                if (e) CFRelease(e);
                if (!CGRectContainsPoint(box, to)) to = CGPointMake(CGRectGetMidX(box), CGRectGetMidY(box));
                ok = true;
            }
            CFRelease(a);
            // An app that took long to answer does not undo what was found since.
            pthread_mutex_lock(&R.lock);
            if (ok && turn == R.aims) { R.aim = to; R.aimed = true; }
            pthread_mutex_unlock(&R.lock);
        }
    });
}
uint32_t dictation_reach_aimed(int32_t *x, int32_t *up) {
    pthread_mutex_lock(&R.lock);
    bool ok = R.aimed;
    CGPoint at = R.aim;
    pthread_mutex_unlock(&R.lock);
    NSScreen *s = NSScreen.mainScreen, *first = NSScreen.screens.firstObject;
    if (!ok || !s || !first) return 0;
    CGFloat k = s.backingScaleFactor;
    *x = (int32_t)((at.x - NSMidX(s.visibleFrame)) * k);
    *up = (int32_t)((NSMaxY(first.frame) - at.y - NSMinY(s.visibleFrame)) * k);
    return 1;
}

void dictation_reach_float(const uint8_t *rgba, uint64_t len, uint32_t w, uint32_t h, uint32_t touch, int32_t x, int32_t up) {
    @autoreleasepool {
        if (!w || !h) { [bubble orderOut:nil]; [air orderOut:nil]; return; }
        if ((uint64_t)w * h * 4 > len) return;
        if (!bubble) bubble = floating([BloodtypeBubble new]);
        NSScreen *s = NSScreen.mainScreen;
        CGFloat k = s ? s.backingScaleFactor : 2;
        NSRect room = s.visibleFrame;
        CGImageRef i = picture(rgba, w, h, true);
        if (!i) return;
        if (x || up) {
            // A window that moves and its picture do not always change together: what flies is a layer that moves in a
            // window as large as the screen, there only for that long.
            if (!air) {
                air = floating([NSView new]);
                air.ignoresMouseEvents = YES;
                drop = [CALayer layer];
                [air.contentView.layer addSublayer:drop];
            }
            NSRect all = s.frame;
            if (!NSEqualRects(air.frame, all)) [air setFrame:all display:NO];
            [CATransaction begin];
            CATransaction.disableActions = YES;
            drop.contentsScale = k;
            drop.frame = CGRectMake(NSMidX(room) - NSMinX(all) + (x - (CGFloat)w / 2) / k, NSMinY(room) - NSMinY(all) + up / k, w / k, h / k);
            drop.contents = (__bridge id)i;
            [CATransaction commit];
            CGImageRelease(i);
            if (!air.visible) [air orderFrontRegardless];
            if (bubble.visible) [bubble orderOut:nil];
            return;
        }
        if (air.visible) [air orderOut:nil];
        bubble.ignoresMouseEvents = !touch;
        // On the edge of the Dock, or of the screen in a full-screen app.
        [bubble setFrame:NSMakeRect(NSMidX(room) - w / k / 2, NSMinY(room), w / k, h / k) display:NO];
        [CATransaction begin];
        CATransaction.disableActions = YES;
        bubble.contentView.layer.contentsScale = k;
        bubble.contentView.layer.contents = (__bridge id)i;
        [CATransaction commit];
        CGImageRelease(i);
        if (!bubble.visible) [bubble orderFrontRegardless];
    }
}

// The font of the app; the system finds others by itself for the letters it lacks.
static CTFontDescriptorRef own;
void dictation_reach_font(const uint8_t *file, uint64_t len) {
    if (own) return;
    CFDataRef d = CFDataCreate(NULL, file, (CFIndex)len);
    if (d) { own = CTFontManagerCreateFontDescriptorFromData(d); CFRelease(d); }
}

uint64_t dictation_reach_text(const uint8_t *text, uint64_t len, float px, uint32_t weight, uint8_t *to, uint64_t cap) {
    (void)weight;
    if (len == 0 || len > 8192 || px < 1) return 0;
    @autoreleasepool {
        NSString *s = [[NSString alloc] initWithBytes:text length:len encoding:NSUTF8StringEncoding];
        CTFontRef f = own ? CTFontCreateWithFontDescriptor(own, px, NULL) : CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, px, NULL);
        if (!s || !f) { if (f) CFRelease(f); return 0; }
        NSAttributedString *a = [[NSAttributedString alloc] initWithString:s attributes:@{ (__bridge id)kCTFontAttributeName: (__bridge id)f, (__bridge id)kCTForegroundColorAttributeName: (__bridge id)CGColorGetConstantColor(kCGColorWhite) }];
        CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)a);
        double up = ceil(CTFontGetAscent(f)), rows = up + ceil(CTFontGetDescent(f)) + 1, wide = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
        uint32_t w = (uint32_t)ceil(wide) + 3, h = (uint32_t)rows;
        uint64_t got = 0;
        if ((uint64_t)w * h <= cap) {
            memset(to, 0, (size_t)w * h);
            CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
            CGContextRef c = CGBitmapContextCreate(to, w, h, 8, w, gray, (CGBitmapInfo)kCGImageAlphaNone);
            if (c) {
                CGContextSetShouldSmoothFonts(c, false);
                CGContextSetTextPosition(c, 1, h - up);
                CTLineDraw(line, c);
                CGContextRelease(c);
                got = (uint64_t)w << 32 | (uint64_t)up << 16 | h;
            }
            CGColorSpaceRelease(gray);
        }
        CFRelease(line);
        CFRelease(f);
        return got;
    }
}

uint32_t dictation_reach_letter(uint32_t key) {
    int mac = mac_of(key);
    if (mac < 0) return 0;
    TISInputSourceRef from = TISCopyCurrentKeyboardLayoutInputSource();
    CFDataRef d = from ? TISGetInputSourceProperty(from, kTISPropertyUnicodeKeyLayoutData) : NULL;
    UniChar u[4] = { 0 };
    UniCharCount n = 0;
    UInt32 dead = 0;
    if (d) UCKeyTranslate((const UCKeyboardLayout *)(const void *)CFDataGetBytePtr(d), (UInt16)mac, kUCKeyActionDisplay, 0, LMGetKbdType(), kUCKeyTranslateNoDeadKeysMask, &dead, 4, &n, u);
    if (from) CFRelease(from);
    return n == 1 && u[0] > 32 && !(u[0] >= 0xf700 && u[0] < 0xf900) ? u[0] : 0;
}

uint64_t dictation_reach_tongue(uint8_t *to, uint64_t cap) {
    @autoreleasepool {
        NSData *d = [NSLocale.preferredLanguages.firstObject dataUsingEncoding:NSUTF8StringEncoding];
        if (!d || d.length > cap) return 0;
        memcpy(to, d.bytes, d.length);
        return d.length;
    }
}

uint32_t dictation_reach_seen(void) {
    @autoreleasepool {
        for (NSWindow *w in NSApp.windows) if (w.occlusionState & NSWindowOcclusionStateVisible) return 1;
        return 0;
    }
}

int32_t dictation_reach_zone(void) { @autoreleasepool { return (int32_t)NSTimeZone.localTimeZone.secondsFromGMT; } }

// A file that the system reads as the person signs in: it can say `--quiet`, which a login item cannot.
uint32_t dictation_reach_boot(uint32_t set) {
    @autoreleasepool {
        NSString *dir = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/LaunchAgents"], *file = [dir stringByAppendingPathComponent:@"bloodtype.plist"];
        NSFileManager *files = NSFileManager.defaultManager;
        NSString *me = NSBundle.mainBundle.executablePath;
        if (set == 1 && me) {
            [files createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
            [@{ @"Label": @"bloodtype", @"ProgramArguments": @[me, @"--quiet"], @"RunAtLoad": @YES, @"ProcessType": @"Interactive" } writeToURL:[NSURL fileURLWithPath:file] error:nil];
        } else if (set == 0) [files removeItemAtPath:file error:nil];
        return [files fileExistsAtPath:file];
    }
}

void dictation_reach_copy(const uint8_t *text, uint64_t len) {
    @autoreleasepool {
        NSString *s = [[NSString alloc] initWithBytes:text length:len encoding:NSUTF8StringEncoding];
        if (!s) return;
        [NSPasteboard.generalPasteboard clearContents];
        [NSPasteboard.generalPasteboard setString:s forType:NSPasteboardTypeString];
    }
}
