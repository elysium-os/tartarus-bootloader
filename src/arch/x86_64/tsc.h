#pragma once

#include <stdint.h>

extern uint64_t g_x86_64_tsc_frequency;

uint64_t x86_64_tsc_read();

void x86_64_tsc_calibrate();
