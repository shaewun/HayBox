#pragma once

#include <stdint.h>

namespace fake {
    inline int usb_locks_held = 0;
}

inline uint32_t save_and_disable_interrupts() {
    return fake::usb_locks_held++;
}
inline void restore_interrupts(uint32_t previous) {
    fake::usb_locks_held = previous;
}
