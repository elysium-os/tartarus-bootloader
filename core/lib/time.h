#pragma once

#include <stdint.h>

typedef uint64_t time_t;

time_t time_datetime_to_unix_time(unsigned int year, unsigned int month, unsigned int day, unsigned int hour, unsigned int minute, unsigned int second);

static inline uint64_t time_microseconds_to_ticks(uint32_t microseconds, uint64_t frequency) {
    return (microseconds / 1000000) * frequency + ((microseconds % 1000000) * frequency + 999999) / 1000000;
}
