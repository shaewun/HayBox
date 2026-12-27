#pragma once

#include <stdint.h>

/** @brief The same numbers on every run and every PC (splitmix64). */
class Random {
  public:
    explicit Random(uint64_t seed) : _state(seed) {}

    uint64_t Next() {
        uint64_t z = (_state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    uint32_t Below(uint32_t limit) { return Next() % limit; }

    /** @brief Buttons held, from one in two down to one in sixteen */
    uint64_t Buttons() {
        uint64_t buttons = Next();
        for (uint32_t i = Below(4); i > 0; i--)
            buttons &= Next();
        return buttons;
    }

  private:
    uint64_t _state;
};
