// Changed: files dropped on a window. The shell keeps what the last drop held, one path or `file://`
// address a line, and where it fell, then posts the hotkey `UI_DROP_ID`, which no keyboard can send.
// The app takes it with `blood_ui_take_drop`. Included once, by each system's shell.
#pragma once
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define UI_DROP_ID  7611
#define UI_DROP_MAX (1024u * 1024u)

static atomic_flag g_drop_lock = ATOMIC_FLAG_INIT;
static uint8_t    *g_drop_text;
static size_t      g_drop_len;
static double      g_drop_x, g_drop_y;

// Copies `text`; `x` and `y` are in the window's points. Answers whether there is a drop to tell of.
static bool ui_drop_keep(const void *text, size_t len, double x, double y) {
    if (!text || len == 0u || len > UI_DROP_MAX) return false;
    uint8_t *copy = malloc(len);
    if (!copy) return false;
    memcpy(copy, text, len);
    while (atomic_flag_test_and_set_explicit(&g_drop_lock, memory_order_acquire)) { }
    uint8_t *old = g_drop_text;
    g_drop_text = copy;
    g_drop_len = len;
    g_drop_x = x;
    g_drop_y = y;
    atomic_flag_clear_explicit(&g_drop_lock, memory_order_release);
    free(old);
    return true;
}

// Fills `out` with the last drop and forgets it; `place` gets x then y. With no `out`, only its length.
uint64_t blood_ui_take_drop(uint8_t *out, uint64_t cap, double *place, uint64_t place_len) {
    uint8_t *old = NULL;
    while (atomic_flag_test_and_set_explicit(&g_drop_lock, memory_order_acquire)) { }
    uint64_t n = g_drop_text ? (uint64_t)g_drop_len : 0u;
    if (out && n > 0u && n <= cap) {
        memcpy(out, g_drop_text, (size_t)n);
        if (place && place_len >= 2u) { place[0] = g_drop_x; place[1] = g_drop_y; }
        old = g_drop_text;
        g_drop_text = NULL;
        g_drop_len = 0u;
    }
    atomic_flag_clear_explicit(&g_drop_lock, memory_order_release);
    free(old);
    return n;
}
