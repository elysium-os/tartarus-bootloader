#include "common/log.h"
#include "graphics/draw.h"
#include "graphics/font.h"
#include "lib/container.h"
#include "memory/heap.h"
#include "ui/screen.h"

#include <stddef.h>
#include <stdint.h>

#define SCREEN_FB(SCREEN) (CONTAINER_OF((SCREEN), screen_fb_t, common))

#define MIN_COLS 80
#define MIN_ROWS 25

#define COLOR_BACKGROUND 0x000000
#define COLOR_NORMAL 0xC0C0C0
#define COLOR_DIM 0x808080
#define COLOR_TITLE 0xFFFFFF

typedef struct {
    screen_t common;
    fb_t *fb;
    const font_t *font;
    uint32_t scale;
    uint32_t origin_x;
    uint32_t origin_y;
} screen_fb_t;

static const font_t *const g_fonts[] = {&g_font_spleen_32x64, &g_font_spleen_16x32, &g_font_spleen_12x24, &g_font_spleen_8x16};

static void style_colors(screen_style_t style, uint32_t *fg, uint32_t *bg) {
    *bg = COLOR_BACKGROUND;
    switch(style) {
        case SCREEN_STYLE_NORMAL: *fg = COLOR_NORMAL; break;
        case SCREEN_STYLE_DIM:    *fg = COLOR_DIM; break;
        case SCREEN_STYLE_TITLE:  *fg = COLOR_TITLE; break;
        case SCREEN_STYLE_SELECTED:
            *fg = COLOR_BACKGROUND;
            *bg = COLOR_NORMAL;
            break;
    }
}

static void screen_fb_clear(screen_t *screen) {
    screen_fb_t *screen_fb = SCREEN_FB(screen);
    draw_fill_rect(screen_fb->fb, 0, 0, screen_fb->fb->width, screen_fb->fb->height, COLOR_BACKGROUND);
}

static void screen_fb_write(screen_t *screen, uint32_t col, uint32_t row, const char *text, uint32_t max_length, screen_style_t style) {
    screen_fb_t *screen_fb = SCREEN_FB(screen);
    if(col >= screen->cols || row >= screen->rows) return;
    if(max_length > screen->cols - col) max_length = screen->cols - col;

    uint32_t fg, bg;
    style_colors(style, &fg, &bg);

    uint32_t cell_width = screen_fb->font->width * screen_fb->scale;
    uint32_t cell_height = screen_fb->font->height * screen_fb->scale;
    uint32_t y = screen_fb->origin_y + row * cell_height;
    for(uint32_t i = 0; i < max_length; i++) {
        char ch = ' ';
        if(*text != '\0') ch = *text++;
        draw_char(screen_fb->fb, screen_fb->origin_x + (col + i) * cell_width, y, ch, screen_fb->font, screen_fb->scale, fg, bg);
    }
}

screen_t *screen_fb_create(fb_t *fb) {
    size_t font_count = sizeof(g_fonts) / sizeof(g_fonts[0]);
    const font_t *font = g_fonts[font_count - 1];
    uint32_t scale = 1;
    for(size_t i = 0; i < font_count; i++) {
        uint32_t scale_x = fb->width / (g_fonts[i]->width * MIN_COLS);
        uint32_t scale_y = fb->height / (g_fonts[i]->height * MIN_ROWS);
        uint32_t fit = scale_x < scale_y ? scale_x : scale_y;
        if(fit == 0) continue;

        font = g_fonts[i];
        scale = fit;
        break;
    }

    uint32_t cell_width = font->width * scale;
    uint32_t cell_height = font->height * scale;
    uint32_t cols = fb->width / cell_width;
    uint32_t rows = fb->height / cell_height;
    log(LOG_LEVEL_DEBUG, "Screen uses %ux%u font at scale %u (%ux%u cells)", font->width, font->height, scale, cols, rows);

    screen_fb_t *screen_fb = heap_alloc(sizeof(screen_fb_t));
    *screen_fb = (screen_fb_t) {
        .common = {.cols = cols, .rows = rows, .clear = screen_fb_clear, .write = screen_fb_write},
        .fb = fb,
        .font = font,
        .scale = scale,
        .origin_x = (fb->width - cols * cell_width) / 2,
        .origin_y = (fb->height - rows * cell_height) / 2,
    };
    return &screen_fb->common;
}

void screen_fb_destroy(screen_t *screen) {
    heap_free(SCREEN_FB(screen));
}
