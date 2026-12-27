#pragma once

#include <Arduino.h>

#define GPIO_IN false
#define GPIO_OUT true
#define PICO_DEFAULT_LED_PIN 25

namespace fake {
    // Buttons connect their pin to ground, so a pin reads low while its button is held.
    inline bool pin_is_grounded[30] = {};
}

inline void gpio_init(uint) {}
inline void gpio_set_dir(uint, bool) {}
inline void gpio_pull_up(uint) {}
inline void gpio_pull_down(uint) {}
inline void gpio_put(uint, bool) {}
inline bool gpio_get(uint pin) {
    return !fake::pin_is_grounded[pin];
}
inline void tight_loop_contents() {}

typedef uint64_t absolute_time_t;

inline absolute_time_t get_absolute_time() {
    return fake::now_ms * 1000ULL;
}
inline uint32_t to_ms_since_boot(absolute_time_t time) {
    return time / 1000;
}
inline void busy_wait_us(uint64_t) {}

// The fake controller never restarts through the watchdog.
inline bool watchdog_caused_reboot() {
    return false;
}
struct FakeWatchdog {
    uint32_t scratch[8];
};
inline FakeWatchdog *watchdog_hw = nullptr;

inline bool time_reached(absolute_time_t time) {
    return fake::now_ms * 1000ULL >= time;
}
inline absolute_time_t make_timeout_time_ms(uint32_t ms) {
    return (fake::now_ms + ms) * 1000ULL;
}
