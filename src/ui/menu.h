#pragma once

#include "ui/screen.h"

#include <stddef.h>

typedef struct {
    const char *title;
    const char **items;
    size_t item_count;
    size_t default_item;
    int timeout;
} menu_t;

size_t menu_run(screen_t *screen, const menu_t *menu);
