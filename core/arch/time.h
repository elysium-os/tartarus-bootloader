#pragma once

#include "lib/time.h"

#include <stdint.h>

void arch_time_initialize();

time_t arch_time();

void arch_time_stall(uint32_t microseconds);
