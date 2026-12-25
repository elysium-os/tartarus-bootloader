#include "arch/input.h"

#include "arch/uefi/uefi.h"

#define CHAR_ESCAPE 0x1B

bool arch_input_poll(input_key_t *key) {
    SIMPLE_INPUT_INTERFACE *con_in = g_uefi_system_table->ConIn;
    if(con_in == nullptr) return false;

    EFI_INPUT_KEY efi_key;
    EFI_STATUS status = con_in->ReadKeyStroke(con_in, &efi_key);
    if(EFI_ERROR(status)) return false;

    *key = (input_key_t) {.type = INPUT_KEY_OTHER};
    switch(efi_key.ScanCode) {
        case SCAN_UP:        key->type = INPUT_KEY_UP; return true;
        case SCAN_DOWN:      key->type = INPUT_KEY_DOWN; return true;
        case SCAN_LEFT:      key->type = INPUT_KEY_LEFT; return true;
        case SCAN_RIGHT:     key->type = INPUT_KEY_RIGHT; return true;
        case SCAN_HOME:      key->type = INPUT_KEY_HOME; return true;
        case SCAN_END:       key->type = INPUT_KEY_END; return true;
        case SCAN_PAGE_UP:   key->type = INPUT_KEY_PAGE_UP; return true;
        case SCAN_PAGE_DOWN: key->type = INPUT_KEY_PAGE_DOWN; return true;
        case SCAN_ESC:       key->type = INPUT_KEY_ESCAPE; return true;
        case SCAN_NULL:      break;
        default:             return true;
    }

    switch(efi_key.UnicodeChar) {
        case CHAR_CARRIAGE_RETURN:
        case CHAR_LINEFEED:        key->type = INPUT_KEY_ENTER; return true;
        case CHAR_BACKSPACE:       key->type = INPUT_KEY_BACKSPACE; return true;
        case CHAR_ESCAPE:          key->type = INPUT_KEY_ESCAPE; return true;
    }

    if(efi_key.UnicodeChar >= 0x20 && efi_key.UnicodeChar <= 0x7E) {
        key->type = INPUT_KEY_CHAR;
        key->ch = (char) efi_key.UnicodeChar;
    }

    return true;
}
