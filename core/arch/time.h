#pragma once

#include "lib/time.h"

#include <stdint.h>

time_t arch_time();

void arch_time_stall(uint32_t microseconds);
