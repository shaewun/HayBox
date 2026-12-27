#ifndef _MODES_DPAD_BUTTONS_HPP
#define _MODES_DPAD_BUTTONS_HPP

#include "core/state.hpp"

/*
 * D-pad controls shared by the platform fighter modes, on top of the Mod X + Mod Y layer that each
 * mode has. All buttons here are logical buttons, meaning after remapping.
 *
 *   LT3                    While held, the four C-stick buttons are D-pad directions instead. Unlike
 *                          Mod X + Mod Y, it leaves the left stick alone.
 *   MB4 / MB5 / MB6 / MB7  D-pad Up / Down / Left / Right
 */
namespace dpad_buttons {
    /**
     * @brief Add the directions from these buttons to any that the mode already set.
     *
     * @param inputs While LT3 is held, the C-stick buttons are released in here, so that they neither
     * move the C-stick nor change up-B angles
     */
    void handle(InputState &inputs, OutputState &outputs);
}

#endif
