#include "core/remap.hpp"

#include "core/state.hpp"
#include "util/state_util.hpp"

uint64_t remap_by_list(
    uint64_t physical_buttons,
    const ButtonRemap *remaps,
    size_t remaps_count
) {
    uint64_t logical_buttons = 0;

    // Keep track of which buttons have been remapped so that we can prevent macro remapping.
    uint64_t physical_buttons_already_remapped = 0;
    for (size_t i = 0; i < remaps_count; i++) {
        const ButtonRemap &remapping = remaps[i];
        // If this physical button was already remapped to something else, ignore this remapping.
        // This is to prevent creating macro behaviour through remapping.
        if (get_button(physical_buttons_already_remapped, remapping.physical_button)) {
            continue;
        }

        // Either use the value of the physical button, or if the physical button is not pressed,
        // but the target button has another physical button remapped to it, and is considered to be
        // pressed, leave it as pressed.
        bool should_be_pressed = get_button(physical_buttons, remapping.physical_button) ||
                                 get_button(logical_buttons, remapping.activates);
        set_button(logical_buttons, remapping.activates, should_be_pressed);

        // Track which buttons have been remapped.
        set_button(physical_buttons_already_remapped, remapping.physical_button, true);
    }

    // Copy over original button states for buttons that were not remapped.
    return logical_buttons | (physical_buttons & ~physical_buttons_already_remapped);
}

#ifndef __AVR__

void RemapTable::Build(const ButtonRemap *remaps, size_t remaps_count) {
    _unchanged = ~0ULL;
    _moved = 0;

    uint64_t already_remapped = 0;
    for (size_t i = 0; i < remaps_count; i++) {
        const uint8_t physical = remaps[i].physical_button;
        const uint8_t logical = remaps[i].activates;
        if (physical == BTN_UNSPECIFIED || physical > 64) {
            continue;
        }

        const uint64_t physical_mask = 1ULL << (physical - 1);
        if (already_remapped & physical_mask) {
            continue;
        }
        already_remapped |= physical_mask;

        if (logical == physical) {
            continue;
        }
        _unchanged &= ~physical_mask;
        if (logical == BTN_UNSPECIFIED || logical > 64) {
            continue;
        }
        _moved |= physical_mask;
        _logical_bit[physical - 1] = logical - 1;
    }
}

uint64_t RemapTable::Apply(uint64_t physical_buttons) const {
    const uint64_t unchanged = physical_buttons & _unchanged;
    const uint64_t moved = physical_buttons & _moved;
    if (moved == 0) {
        return unchanged;
    }

    // Work on 32-bit halves, because 64-bit shifts are library calls on a Cortex-M0+.
    uint32_t logical_halves[2] = { (uint32_t)unchanged, (uint32_t)(unchanged >> 32) };
    const uint32_t moved_halves[2] = { (uint32_t)moved, (uint32_t)(moved >> 32) };
    for (uint8_t half = 0; half < 2; half++) {
        uint32_t remaining = moved_halves[half];
        while (remaining != 0) {
            const uint8_t physical_bit = half * 32 + __builtin_ctzl(remaining);
            remaining &= remaining - 1;
            const uint8_t logical_bit = _logical_bit[physical_bit];
            logical_halves[logical_bit / 32] |= 1UL << (logical_bit % 32);
        }
    }
    return logical_halves[0] | ((uint64_t)logical_halves[1] << 32);
}

#endif
