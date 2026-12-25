#include "menu.h"

#include "arch/input.h"
#include "arch/time.h"
#include "common/log.h"
#include "ui/screen.h"

#include <stddef.h>
#include <stdint.h>

#define POLL_INTERVAL_MS 10

#define MARGIN_X 2
#define ITEM_PADDING 2
#define TITLE_ROW 1
#define LIST_ROW 3
#define FOOTER_ROWS 4

#define HELP_TEXT "Use the arrow keys to select an entry and press Enter to boot it."

typedef struct {
    screen_t *screen;
    const menu_t *menu;
    uint32_t width;
    uint32_t list_rows;
    uint32_t help_row;
    uint32_t countdown_row;
    size_t top;
    size_t selected;
} menu_state_t;

static size_t append_string(char *buffer, size_t size, size_t length, const char *str) {
    while(*str != '\0' && length + 1 < size) buffer[length++] = *str++;
    buffer[length] = '\0';
    return length;
}

static size_t append_uint(char *buffer, size_t size, size_t length, unsigned int value) {
    char digits[10];
    int count = 0;
    do {
        digits[count++] = (char) ('0' + value % 10);
        value /= 10;
    } while(value > 0);

    while(count > 0 && length + 1 < size) buffer[length++] = digits[--count];
    buffer[length] = '\0';
    return length;
}

static void draw_item(menu_state_t *state, size_t index) {
    uint32_t row = LIST_ROW + (uint32_t) (index - state->top);
    screen_style_t style = index == state->selected ? SCREEN_STYLE_SELECTED : SCREEN_STYLE_NORMAL;
    state->screen->write(state->screen, MARGIN_X, row, "", ITEM_PADDING, style);
    state->screen->write(state->screen, MARGIN_X + ITEM_PADDING, row, state->menu->items[index], state->width - ITEM_PADDING, style);
}

static void draw_items(menu_state_t *state) {
    for(uint32_t i = 0; i < state->list_rows; i++) {
        size_t index = state->top + i;
        if(index < state->menu->item_count) {
            draw_item(state, index);
        } else {
            state->screen->write(state->screen, MARGIN_X, LIST_ROW + i, "", state->width, SCREEN_STYLE_NORMAL);
        }
    }
}

static void draw_countdown(menu_state_t *state, unsigned int seconds) {
    char text[256];
    size_t length = append_string(text, sizeof(text), 0, "Booting ");
    length = append_string(text, sizeof(text), length, state->menu->items[state->selected]);
    length = append_string(text, sizeof(text), length, " in ");
    length = append_uint(text, sizeof(text), length, seconds);
    append_string(text, sizeof(text), length, seconds == 1 ? " second." : " seconds.");
    state->screen->write(state->screen, MARGIN_X, state->countdown_row, text, state->width, SCREEN_STYLE_NORMAL);
}

static void select_item(menu_state_t *state, size_t index) {
    if(index == state->selected) return;

    size_t previous = state->selected;
    size_t previous_top = state->top;
    state->selected = index;

    if(index < state->top) state->top = index;
    if(index >= state->top + state->list_rows) state->top = index - state->list_rows + 1;

    if(state->top != previous_top) {
        draw_items(state);
        return;
    }
    draw_item(state, previous);
    draw_item(state, index);
}

size_t menu_run(screen_t *screen, const menu_t *menu) {
    if(menu->item_count == 0) return 0;

    uint32_t width = screen->cols > 2 * MARGIN_X ? screen->cols - 2 * MARGIN_X : screen->cols;
    uint32_t reserved_rows = LIST_ROW + FOOTER_ROWS;
    menu_state_t state = {
        .screen = screen,
        .menu = menu,
        .width = width,
        .list_rows = screen->rows > reserved_rows ? screen->rows - reserved_rows : 1,
        .help_row = screen->rows > 3 ? screen->rows - 3 : 0,
        .countdown_row = screen->rows > 2 ? screen->rows - 2 : 0,
        .top = 0,
        .selected = menu->default_item < menu->item_count ? menu->default_item : 0,
    };
    if(state.selected >= state.list_rows) state.top = state.selected - state.list_rows + 1;

    input_key_t key;
    while(arch_input_poll(&key));

    screen->clear(screen);
    screen->write(screen, MARGIN_X, TITLE_ROW, menu->title, width, SCREEN_STYLE_TITLE);
    screen->write(screen, MARGIN_X, state.help_row, HELP_TEXT, width, SCREEN_STYLE_DIM);
    draw_items(&state);

    bool counting = menu->timeout >= 0;
    uint64_t remaining_ms = (uint64_t) menu->timeout * 1000;
    unsigned int shown_seconds = menu->timeout;
    if(counting) draw_countdown(&state, shown_seconds);

    while(true) {
        if(!arch_input_poll(&key)) {
            arch_time_stall(POLL_INTERVAL_MS * 1000);
            if(!counting) continue;

            remaining_ms = remaining_ms > POLL_INTERVAL_MS ? remaining_ms - POLL_INTERVAL_MS : 0;
            if(remaining_ms == 0) return state.selected;

            unsigned int seconds = (unsigned int) ((remaining_ms + 999) / 1000);
            if(seconds != shown_seconds) {
                shown_seconds = seconds;
                draw_countdown(&state, seconds);
            }

            continue;
        }

        if(counting) {
            counting = false;
            screen->write(screen, MARGIN_X, state.countdown_row, "", width, SCREEN_STYLE_NORMAL);
        }

        size_t last = menu->item_count - 1;
        switch(key.type) {
            case INPUT_KEY_ENTER:     return state.selected;
            case INPUT_KEY_UP:        select_item(&state, state.selected > 0 ? state.selected - 1 : last); break;
            case INPUT_KEY_DOWN:      select_item(&state, state.selected < last ? state.selected + 1 : 0); break;
            case INPUT_KEY_HOME:      select_item(&state, 0); break;
            case INPUT_KEY_END:       select_item(&state, last); break;
            case INPUT_KEY_PAGE_UP:   select_item(&state, state.selected > state.list_rows ? state.selected - state.list_rows : 0); break;
            case INPUT_KEY_PAGE_DOWN: select_item(&state, last - state.selected > state.list_rows ? state.selected + state.list_rows : last); break;
            default:                  break;
        }
    }
}
