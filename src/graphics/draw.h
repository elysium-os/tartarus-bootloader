#pragma once

#include "arch/fb.h"
#include "graphics/font.h"

#include <stdint.h>

void draw_fill_rect(fb_t *fb, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t color);

void draw_char(fb_t *fb, uint32_t x, uint32_t y, char ch, const font_t *font, uint32_t scale, uint32_t fg, uint32_t bg);
