#include "draw.h"

#include "graphics/font.h"

#include <stddef.h>
#include <stdint.h>

static uint32_t scale_channel(uint32_t value, uint8_t size) {
    if(size >= 8) return value << (size - 8);
    return value >> (8 - size);
}

static uint32_t to_native(const fb_t *fb, uint32_t color) {
    uint32_t r = scale_channel((color >> 16) & 0xFF, fb->mask_red_size);
    uint32_t g = scale_channel((color >> 8) & 0xFF, fb->mask_green_size);
    uint32_t b = scale_channel(color & 0xFF, fb->mask_blue_size);
    return (r << fb->mask_red_position) | (g << fb->mask_green_position) | (b << fb->mask_blue_position);
}

static void fill_native(fb_t *fb, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t native) {
    if(x >= fb->width || y >= fb->height) return;
    if(width > fb->width - x) width = fb->width - x;
    if(height > fb->height - y) height = fb->height - y;

    uint32_t bytes_per_pixel = (fb->bpp + 7) / 8;
    uint8_t *row = (uint8_t *) fb->address + (size_t) y * fb->pitch + (size_t) x * bytes_per_pixel;
    for(uint32_t i = 0; i < height; i++, row += fb->pitch) {
        switch(bytes_per_pixel) {
            case 4:
                for(uint32_t j = 0; j < width; j++) ((uint32_t *) row)[j] = native;
                break;
            case 3:
                for(uint32_t j = 0; j < width; j++) {
                    row[j * 3 + 0] = (uint8_t) native;
                    row[j * 3 + 1] = (uint8_t) (native >> 8);
                    row[j * 3 + 2] = (uint8_t) (native >> 16);
                }
                break;
            case 2:
                for(uint32_t j = 0; j < width; j++) ((uint16_t *) row)[j] = (uint16_t) native;
                break;
            case 1:
                for(uint32_t j = 0; j < width; j++) row[j] = (uint8_t) native;
                break;
        }
    }
}

void draw_fill_rect(fb_t *fb, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t color) {
    fill_native(fb, x, y, width, height, to_native(fb, color));
}

static bool glyph_pixel(const uint8_t *row, uint32_t col) {
    return (row[col / 8] & (0x80 >> (col % 8))) != 0;
}

void draw_char(fb_t *fb, uint32_t x, uint32_t y, char ch, const font_t *font, uint32_t scale, uint32_t fg, uint32_t bg) {
    uint32_t native_fg = to_native(fb, fg);
    uint32_t native_bg = to_native(fb, bg);

    uint32_t row_size = font_row_size(font);
    const uint8_t *row = font_glyph(font, ch);
    for(uint32_t i = 0; i < font->height; i++, row += row_size) {
        uint32_t run_start = 0;
        bool run_set = glyph_pixel(row, 0);
        for(uint32_t col = 1; col <= font->width; col++) {
            bool set = col < font->width && glyph_pixel(row, col);
            if(col < font->width && set == run_set) continue;

            fill_native(fb, x + run_start * scale, y + i * scale, (col - run_start) * scale, scale, run_set ? native_fg : native_bg);
            run_start = col;
            run_set = set;
        }
    }
}
