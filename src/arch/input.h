#pragma once

typedef enum {
    INPUT_KEY_OTHER, // a key without a translation
    INPUT_KEY_CHAR, // printable ASCII
    INPUT_KEY_ENTER,
    INPUT_KEY_ESCAPE,
    INPUT_KEY_BACKSPACE,
    INPUT_KEY_UP,
    INPUT_KEY_DOWN,
    INPUT_KEY_LEFT,
    INPUT_KEY_RIGHT,
    INPUT_KEY_HOME,
    INPUT_KEY_END,
    INPUT_KEY_PAGE_UP,
    INPUT_KEY_PAGE_DOWN,
} input_key_type_t;

typedef struct {
    input_key_type_t type;
    char ch;
} input_key_t;

/// Read a pending key press without blocking.
/// @returns false if no key press is pending
bool arch_input_poll(input_key_t *key);
