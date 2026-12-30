// What dictation asks of a system: keys held anywhere, an icon in its bar, a picture that floats at the bottom of the
// screen, words written in whatever app is in front, words drawn. Used by `reach.blood`; one file for each system.
#pragma once
#include <stdint.h>

// What happens, as `reach_next` answers it: one of these, and in the bits above the first eight, which key or line.
enum { REACH_DOWN = 1, REACH_UP = 2, REACH_OTHER = 3, REACH_ESCAPE = 4, REACH_MENU = 5, REACH_CLICK = 6, REACH_KEY_DOWN = 7, REACH_KEY_UP = 8, REACH_CALLED = 9, REACH_ACCESS = 10 };
// Keys go by their number on a USB keyboard (HID usage page 7), and this one for the Fn of a Mac.
enum { REACH_FN = 0xff };
// How it went. REACH_LOCKED: the system lets no app write there (an app of the administrator, a password field).
enum { REACH_DONE = 0, REACH_LOCKED = 1, REACH_NOWHERE = 2, REACH_MOVED = 3, REACH_NOT_ALLOWED = 4, REACH_FAILED = 5, REACH_NOT_HERE = 6, REACH_ALREADY = 7 };

// Listens to the keys, and with `bar` puts the icon in the bar. REACH_ALREADY: the app runs, and was told REACH_CALLED.
int32_t dictation_reach_start(uint32_t bar);
void dictation_reach_stop(void);
// The one or two keys to hold: REACH_DOWN when all are, REACH_UP when one no longer is. 0 and 0: every key is told
// instead, by REACH_KEY_DOWN and REACH_KEY_UP, while a window of this program is in front.
void dictation_reach_keys(uint32_t a, uint32_t b);
// Waits for what happens, at most `ms`. `at` is when, in milliseconds of a clock that only goes forward.
uint32_t dictation_reach_next(uint32_t ms, uint64_t *at);
// Whether the keys can be heard in every app; a Mac asks the person first. REACH_ACCESS says that it changed. `ask`: opens
// the place where it is given.
uint32_t dictation_reach_allowed(uint32_t ask);
// The picture of the bar's icon: `side` by `side`, RGBA.
// How many pixels wide the icon is best.
uint32_t dictation_reach_icon_side(void);
void dictation_reach_icon(const uint8_t *rgba, uint64_t len, uint32_t side);
// The lines of its menu, one a line; those that begin with '-' cannot be chosen, an empty one is a rule.
void dictation_reach_menu(const uint8_t *lines, uint64_t len);
// What is in front, to know later whether it still is. 0: nothing.
uint64_t dictation_reach_front(void);
// The name of the app in front. Answers its length.
uint64_t dictation_reach_front_name(uint8_t *to, uint64_t cap);
// Writes UTF-8 where the cursor is, as if typed: the clipboard is left alone. `front`: only if that is still in front,
// 0 for whatever is.
int32_t dictation_reach_write(const uint8_t *text, uint64_t len, uint64_t front);
// Whether the person typed something since the last time this was asked; the keys to hold do not count.
uint32_t dictation_reach_touched(void);
// How long ago the person typed, in ms; the keys to hold do not count. UINT32_MAX: not yet.
uint32_t dictation_reach_typed(void);
// Looks at what was just written, to see what the person makes of it: only that place of that field, never a password. It is
// found by itself: when the letters before the cursor are not `text`, nothing is looked at, then or later.
void dictation_reach_follow(const uint8_t *text, uint64_t len);
// Reads that place once more, without waiting for it: as many letters as were written, and those that were added since, 64 at
// most.
void dictation_reach_reread(void);
// What was read since the last time this was asked: its length and 1, or 0 when there is nothing new.
uint64_t dictation_reach_reading(uint8_t *to, uint64_t cap);
void dictation_reach_unfollow(void);
// Whether this system lets it look there.
uint32_t dictation_reach_follows(void);
// What was freed goes back to the system: called when the models left.
void dictation_reach_give_back(void);
// Pixels of the screen in front for a point, in thousandths.
uint32_t dictation_reach_scale(void);
// Shows a picture (RGBA, multiplied by its alpha) at the middle of the bottom of the screen, over
// everything; a click on it is told when `touch`. w = 0 hides it. From there it is `x` pixels further right, `up` higher.
void dictation_reach_float(const uint8_t *rgba, uint64_t len, uint32_t w, uint32_t h, uint32_t touch, int32_t x, int32_t up);
// Looks for the cursor of the app in front, without waiting for it. `fresh`: what was found before no longer counts.
void dictation_reach_aim(uint32_t fresh);
// Where it was found: its middle, from the middle of the bottom of the screen, as above. An app that does not tell it is
// aimed at where the mouse is in it, or else at its middle. 0: not known, or not yet.
uint32_t dictation_reach_aimed(int32_t *x, int32_t *up);
// Draws a line of text, white on nothing, `px` high: `to` gets one byte of cover a pixel. Answers width << 32 | rows
// above the line << 16 | rows; 0 when it does not fit in `cap`, or fails. `weight`: 400 to 700.
uint64_t dictation_reach_text(const uint8_t *text, uint64_t len, float px, uint32_t weight, uint8_t *to, uint64_t cap);
// The font for it, which is copied.
void dictation_reach_font(const uint8_t *file, uint64_t len);
// What the key writes on the keyboard that is plugged in; 0: nothing, or not known.
uint32_t dictation_reach_letter(uint32_t key);
// The language of the system: `fr-FR`. Answers its length.
uint64_t dictation_reach_tongue(uint8_t *to, uint64_t cap);
// Whether a window of this program can be seen: neither covered, nor put away, nor behind the lock of the screen.
uint32_t dictation_reach_seen(void);
// Whether the window went because the whole app was asked to quit, and not only closed: a Mac tells them apart.
uint32_t dictation_reach_quits(void);
// Whether the person asked the system for fewer movements.
uint32_t dictation_reach_calm(void);
// Seconds between the clock on the wall here and the one of Greenwich.
int32_t dictation_reach_zone(void);
// Whether the app opens with the computer. `set`: 0 no, 1 yes, 2 only asks. Answers how it is then.
uint32_t dictation_reach_boot(uint32_t set);
// The clipboard gets `text`.
void dictation_reach_copy(const uint8_t *text, uint64_t len);
