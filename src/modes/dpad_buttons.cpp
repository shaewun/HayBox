#include "modes/dpad_buttons.hpp"

void dpad_buttons::handle(InputState &inputs, OutputState &outputs) {
    if (inputs.mb4)
        outputs.dpadUp = true;
    if (inputs.mb5)
        outputs.dpadDown = true;
    if (inputs.mb6)
        outputs.dpadLeft = true;
    if (inputs.mb7)
        outputs.dpadRight = true;

    if (inputs.lt3) {
        if (inputs.rt4)
            outputs.dpadUp = true;
        if (inputs.rt2)
            outputs.dpadDown = true;
        if (inputs.rt3)
            outputs.dpadLeft = true;
        if (inputs.rt5)
            outputs.dpadRight = true;

        inputs.rt2 = false;
        inputs.rt3 = false;
        inputs.rt4 = false;
        inputs.rt5 = false;
    }
}
