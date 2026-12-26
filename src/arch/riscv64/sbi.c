#include "sbi.h"

#include <stdint.h>

#define SBI_EXT_LEGACY_PUTCHAR 1
#define SBI_EXT_HSM 0x48534D

static inline riscv64_sbi_ret_t sbi_call(long eid, long fid, long a0, long a1, long a2) {
    register long r0 asm("a0") = a0;
    register long r1 asm("a1") = a1;
    register long r2 asm("a2") = a2;
    register long r6 asm("a6") = fid;
    register long r7 asm("a7") = eid;
    asm volatile("ecall" : "+r"(r0), "+r"(r1) : "r"(r2), "r"(r6), "r"(r7) : "memory");
    return (riscv64_sbi_ret_t) {.error = r0, .value = r1};
}

void riscv64_sbi_legacy_putc(char ch) {
    sbi_call(SBI_EXT_LEGACY_PUTCHAR, 0, ch, 0, 0);
}

riscv64_sbi_ret_t riscv64_sbi_start_hart(uint64_t hart_id, uint64_t start_address, uint64_t param) {
    return sbi_call(SBI_EXT_HSM, 0, hart_id, start_address, param);
}
