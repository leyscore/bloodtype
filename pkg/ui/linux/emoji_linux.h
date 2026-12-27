// Changed: emoji in colour in every text of the Linux host (pkg/ui/linux/emoji_linux.h). The interface's
// faces have none, so each sequence is found in the run, and one drawing from the computer's own emoji
// font stands in place of the glyphs its letters would have made. text_linux.c draws them and
// wgpu_linux.c measures them: both ask here, so a line is as wide as it is drawn.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb.h>
#include <hb-ft.h>
#include "../ui_ime.h"

// Letters shown in colour unless a mark says otherwise.
static inline bool ui_emoji_in_colour(uint32_t c) {
    static const uint32_t all[][2] = {
        { 0x231a, 0x231b }, { 0x23e9, 0x23ec }, { 0x23f0, 0x23f0 }, { 0x23f3, 0x23f3 }, { 0x25fd, 0x25fe },
        { 0x2614, 0x2615 }, { 0x2648, 0x2653 }, { 0x267f, 0x267f }, { 0x2693, 0x2693 }, { 0x26a1, 0x26a1 },
        { 0x26aa, 0x26ab }, { 0x26bd, 0x26be }, { 0x26c4, 0x26c5 }, { 0x26ce, 0x26ce }, { 0x26d4, 0x26d4 },
        { 0x26ea, 0x26ea }, { 0x26f2, 0x26f3 }, { 0x26f5, 0x26f5 }, { 0x26fa, 0x26fa }, { 0x26fd, 0x26fd },
        { 0x2705, 0x2705 }, { 0x270a, 0x270b }, { 0x2728, 0x2728 }, { 0x274c, 0x274c }, { 0x274e, 0x274e },
        { 0x2753, 0x2755 }, { 0x2757, 0x2757 }, { 0x2795, 0x2797 }, { 0x27b0, 0x27b0 }, { 0x27bf, 0x27bf },
        { 0x2b1b, 0x2b1c }, { 0x2b50, 0x2b50 }, { 0x2b55, 0x2b55 }, { 0x1f004, 0x1f004 }, { 0x1f0cf, 0x1f0cf },
        { 0x1f18e, 0x1f18e }, { 0x1f191, 0x1f19a }, { 0x1f1e6, 0x1f1ff }, { 0x1f201, 0x1f201 }, { 0x1f21a, 0x1f21a },
        { 0x1f22f, 0x1f22f }, { 0x1f232, 0x1f236 }, { 0x1f238, 0x1f23a }, { 0x1f250, 0x1f251 }, { 0x1f300, 0x1f64f },
        { 0x1f680, 0x1f6ff }, { 0x1f7e0, 0x1f7f0 }, { 0x1f90c, 0x1f9ff }, { 0x1fa70, 0x1faff },
    };
    for (uint32_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        if (c < all[i][0]) return false;
        if (c <= all[i][1]) return true;
    }
    return false;
}

static inline uint32_t ui_emoji_bytes(uint32_t c) { return c < 0x80u ? 1u : (c < 0x800u ? 2u : (c < 0x10000u ? 3u : 4u)); }

// The letter at i, 0 past the end.
static inline uint32_t ui_emoji_at(const uint8_t *s, uint32_t len, uint32_t i) {
    return i < len ? ui_utf8_scalar_at(s, len, i) : 0u;
}

// How many bytes the emoji at i takes, with all that makes one drawing of it: its skin, the others it is
// joined to, the two letters of a flag. 0 for anything else, words first of all.
static inline uint32_t ui_emoji_length(const uint8_t *s, uint32_t len, uint32_t i) {
    uint32_t c = ui_emoji_at(s, len, i);
    if (c < 0xa9u) {
        // A digit in its key: the digit, a mark that is often left out, the key.
        if (!((c >= '0' && c <= '9') || c == '#' || c == '*')) return 0u;
        uint32_t mark = ui_emoji_at(s, len, i + 1u) == 0xfe0fu ? 3u : 0u;
        return ui_emoji_at(s, len, i + 1u + mark) == 0x20e3u ? 1u + mark + 3u : 0u;
    }
    uint32_t at = i + ui_emoji_bytes(c);
    uint32_t next = ui_emoji_at(s, len, at);
    if (next == 0xfe0eu || (next != 0xfe0fu && !ui_emoji_in_colour(c))) return 0u;
    if (c >= 0x1f1e6u && c <= 0x1f1ffu) return next >= 0x1f1e6u && next <= 0x1f1ffu ? 8u : 4u;
    bool joined = false;
    while (at < len) {
        c = ui_emoji_at(s, len, at);
        bool part = c == 0x200du || c == 0xfe0fu || c == 0x20e3u || (c >= 0x1f3fbu && c <= 0x1f3ffu) || (c >= 0xe0020u && c <= 0xe007fu);
        if (!part && !joined) break;
        joined = c == 0x200du;
        at += ui_emoji_bytes(c);
    }
    return (at < len ? at : len) - i;
}

// Whether a run may hold one: most hold none, and are left as they are.
static inline bool ui_emoji_maybe(const uint8_t *s, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) if (s[i] == 0xf0u || s[i] == 0xe2u || s[i] == 0xefu) return true;
    return false;
}

// Readies an emoji font for a size, its drawings being of a few sizes only. Answers how much they are
// scaled by to be 'px' pixels, 0 when the font can't be used.
static inline float ui_emoji_size(FT_Face face, float px) {
    if (FT_IS_SCALABLE(face)) return FT_Set_Char_Size(face, 0, (FT_F26Dot6)(px * 64.0f), 72, 72) == 0 ? 1.0f : 0.0f;
    int best = -1;
    for (int k = 0; k < face->num_fixed_sizes; k++) {
        if (best < 0 || face->available_sizes[k].y_ppem > face->available_sizes[best].y_ppem) best = k;
    }
    if (best < 0 || FT_Select_Size(face, best) != 0 || face->size->metrics.y_ppem == 0) return 0.0f;
    return px / (float)face->size->metrics.y_ppem;
}

// The one drawing of the emoji s[0..len) and its advance in the font's own pixels. False when the font
// has none, or would make it of several: its letters are then shown as any others.
static inline bool ui_emoji_shape(hb_font_t *font, hb_buffer_t *buf, const uint8_t *s, uint32_t len, uint32_t *gid, float *adv) {
    hb_buffer_clear_contents(buf);
    hb_buffer_add_utf8(buf, (const char *)s, (int)len, 0, (int)len);
    hb_buffer_guess_segment_properties(buf);
    hb_shape(font, buf, NULL, 0);
    unsigned int n = 0;
    const hb_glyph_info_t *info = hb_buffer_get_glyph_infos(buf, &n);
    const hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(buf, &n);
    uint32_t got = 0;
    for (unsigned int i = 0; i < n; i++) {
        // A mark the font doesn't know takes no room and shows nothing.
        if (pos[i].x_advance == 0) continue;
        if (info[i].codepoint == 0 || got++ > 0) return false;
        *gid = info[i].codepoint;
        *adv = (float)pos[i].x_advance / 64.0f;
    }
    return got == 1;
}
