#pragma once
#include <stdint.h>

typedef struct {
    long error;
    long value;
} riscv64_sbi_ret_t;

void riscv64_sbi_legacy_putc(char ch);
riscv64_sbi_ret_t riscv64_sbi_start_hart(uint64_t hart_id, uint64_t start_address, uint64_t param);
