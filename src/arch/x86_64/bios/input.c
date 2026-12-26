#include "arch/input.h"

#include "arch/x86_64/bios/int.h"

#include <stdint.h>

#define ASCII_BACKSPACE 0x08
#define ASCII_ENTER 0x0D
#define ASCII_ESCAPE 0x1B

#define SCANCODE_HOME 0x47
#define SCANCODE_UP 0x48
#define SCANCODE_PAGE_UP 0x49
#define SCANCODE_LEFT 0x4B
#define SCANCODE_RIGHT 0x4D
#define SCANCODE_END 0x4F
#define SCANCODE_DOWN 0x50
#define SCANCODE_PAGE_DOWN 0x51

bool arch_input_poll(input_key_t *key) {
    x86_64_bios_int_regs_t regs = {.eax = 0x0100};
    x86_64_bios_int_exec(0x16, &regs);
    if(regs.eflags & X86_64_BIOS_INT_REGS_EFLAGS_ZF) return false;

    regs = (x86_64_bios_int_regs_t) {.eax = 0x0000};
    x86_64_bios_int_exec(0x16, &regs);
    uint8_t scancode = (uint8_t) (regs.eax >> 8);
    uint8_t ascii = (uint8_t) regs.eax;

    *key = (input_key_t) {.type = INPUT_KEY_OTHER};

    if(ascii == 0 || ascii == 0xE0) {
        switch(scancode) {
            case SCANCODE_UP:        key->type = INPUT_KEY_UP; break;
            case SCANCODE_DOWN:      key->type = INPUT_KEY_DOWN; break;
            case SCANCODE_LEFT:      key->type = INPUT_KEY_LEFT; break;
            case SCANCODE_RIGHT:     key->type = INPUT_KEY_RIGHT; break;
            case SCANCODE_HOME:      key->type = INPUT_KEY_HOME; break;
            case SCANCODE_END:       key->type = INPUT_KEY_END; break;
            case SCANCODE_PAGE_UP:   key->type = INPUT_KEY_PAGE_UP; break;
            case SCANCODE_PAGE_DOWN: key->type = INPUT_KEY_PAGE_DOWN; break;
        }
        return true;
    }

    switch(ascii) {
        case ASCII_ENTER:     key->type = INPUT_KEY_ENTER; return true;
        case ASCII_ESCAPE:    key->type = INPUT_KEY_ESCAPE; return true;
        case ASCII_BACKSPACE: key->type = INPUT_KEY_BACKSPACE; return true;
    }

    if(ascii >= 0x20 && ascii <= 0x7E) {
        key->type = INPUT_KEY_CHAR;
        key->ch = (char) ascii;
    }

    return true;
}
