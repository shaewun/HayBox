#pragma once

// Stands in for the Arduino core on a PC. Only what the tested sources use.

#include <initializer_list>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// PlatformIO passes these on the command line.
#define FIRMWARE_NAME "HayBox"
#define FIRMWARE_VERSION "3.1.0"
#define DEVICE_NAME "schism"

typedef uint8_t byte;
typedef unsigned int uint;

namespace fake {
    // The clock only moves when a test moves it.
    inline uint32_t now_ms = 0;
}

inline uint32_t millis() {
    return fake::now_ms;
}

inline void delay(uint32_t ms) {
    fake::now_ms += ms;
}

// Macros in the real one, but those break the standard library that the tests use.
template <typename A, typename B> constexpr auto min(A a, B b) {
    return a < b ? a : b;
}
template <typename A, typename B> constexpr auto max(A a, B b) {
    return a > b ? a : b;
}
