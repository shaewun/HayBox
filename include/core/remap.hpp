#ifndef _CORE_REMAP_HPP
#define _CORE_REMAP_HPP

#include "stdlib.hpp"

#include <config.pb.h>

/*
 * Remapping turns physical buttons into logical buttons:
 *   - a physical button is the switch under a finger (ButtonRemap.physical_button)
 *   - a logical button is the action slot a game mode reads (ButtonRemap.activates)
 *
 * Rules, shared by both implementations below:
 *   - A physical button without an entry drives the logical button of the same ID.
 *   - The first entry for a physical button wins, so one switch never drives two actions (no
 *     macros).
 *   - Several physical buttons may drive the same logical button.
 *   - An entry that activates BTN_UNSPECIFIED turns the physical button off.
 */

/**
 * @brief Remap by walking the whole list. Needs no memory, but does the full walk on every call.
 *
 * Used on AVR, where there is not enough RAM for a table per game mode. It is also the reference
 * that RemapTable is tested against.
 */
uint64_t remap_by_list(
    uint64_t physical_buttons,
    const ButtonRemap *remaps,
    size_t remaps_count
);

#ifndef __AVR__

/**
 * @brief The same mapping, worked out once when a profile loads. After that, the cost depends only
 * on how many remapped buttons are held.
 */
class RemapTable {
  public:
    void Build(const ButtonRemap *remaps, size_t remaps_count);
    uint64_t Apply(uint64_t physical_buttons) const;

  private:
    // Physical buttons that drive the logical button of the same ID.
    uint64_t _unchanged = ~0ULL;
    // Physical buttons that drive a different logical button. Those in neither mask are off.
    uint64_t _moved = 0;
    // For each physical button in _moved, the bit of the logical button it drives.
    uint8_t _logical_bit[64] = {};
};

#endif

#endif
