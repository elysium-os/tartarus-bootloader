#pragma once

#include <stdint.h>

#define X86_64_BIOS_INT_16BIT_SEGMENT(value) ((uint16_t) (((uint32_t) (value) & 0xffff0) >> 4))
#define X86_64_BIOS_INT_16BIT_OFFSET(value) ((uint16_t) (((uint32_t) (value) & 0x0000f) >> 0))
#define X86_64_BIOS_INT_16BIT_DESEGMENT(segment, offset) (((uint32_t) (segment) << 4) + (uint32_t) (offset))

#define X86_64_BIOS_INT_REGS_EFLAGS_CF (1 << 0)
#define X86_64_BIOS_INT_REGS_EFLAGS_ZF (1 << 6)

typedef struct [[gnu::packed]] {
    uint16_t gs, fs, es, ds;
    uint32_t eflags, ebp, edi, esi, edx, ecx, ebx, eax;
} x86_64_bios_int_regs_t;

void x86_64_bios_int_exec(uint8_t int_no, x86_64_bios_int_regs_t *regs);
