#pragma once

#include "arch/fb.h"

#include <stdint.h>

typedef enum {
    SCREEN_STYLE_NORMAL,
    SCREEN_STYLE_DIM,
    SCREEN_STYLE_TITLE,
    SCREEN_STYLE_SELECTED,
} screen_style_t;

typedef struct screen {
    uint32_t cols;
    uint32_t rows;

    void (*clear)(struct screen *screen);
    void (*write)(struct screen *screen, uint32_t col, uint32_t row, const char *text, uint32_t max_length, screen_style_t style);
} screen_t;

screen_t *screen_fb_create(fb_t *fb);
void screen_fb_destroy(screen_t *screen);
