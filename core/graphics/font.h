#pragma once

#include "lib/math.h"

#include <stddef.h>
#include <stdint.h>

#define FONT_FIRST_CHAR 0x20
#define FONT_LAST_CHAR 0x7E
#define FONT_GLYPH_COUNT (FONT_LAST_CHAR - FONT_FIRST_CHAR + 1)

typedef struct {
    uint32_t width;
    uint32_t height;
    const uint8_t *glyphs;
} font_t;

extern const font_t g_font_spleen_8x16;
extern const font_t g_font_spleen_12x24;
extern const font_t g_font_spleen_16x32;
extern const font_t g_font_spleen_32x64;

static inline uint32_t font_row_size(const font_t *font) {
    return MATH_DIV_CEIL(font->width, 8);
}

static inline const uint8_t *font_glyph(const font_t *font, char ch) {
    unsigned char uch = (unsigned char) ch;
    if(uch < FONT_FIRST_CHAR || uch > FONT_LAST_CHAR) uch = '?';
    return font->glyphs + (size_t) (uch - FONT_FIRST_CHAR) * font->height * font_row_size(font);
}
