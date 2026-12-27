#pragma once

#include "modes/FgcMode.hpp"
#include "modes/Melee20Button.hpp"
#include "modes/ProjectM.hpp"
#include "modes/Rivals2.hpp"
#include "modes/RivalsOfAether.hpp"
#include "modes/Ultimate.hpp"
#include "support/configs.hpp"
#include "support/random.hpp"

#include <memory>

/*
 * Everything that the game modes output for a fixed series of random inputs, as one number per mode.
 *
 * This file only uses code that stock HayBox has too, so it was also compiled against stock HayBox
 * v3.1.0 to get the numbers in test_modes.cpp. LT3 and MB4-MB7 are never held in it, because those
 * are the only buttons that are meant to behave differently here.
 */

inline const uint64_t new_dpad_buttons = held(BTN_LT3, BTN_MB4, BTN_MB5, BTN_MB6, BTN_MB7);

struct NamedMode {
    const char *name;
    std::shared_ptr<ControllerMode> mode;
};

/** @param mode_configs One for each mode. Has to outlive the modes */
inline std::vector<NamedMode> make_modes(std::vector<GameModeConfig> &mode_configs) {
    mode_configs.assign(
        default_config.game_mode_configs,
        default_config.game_mode_configs + default_config.game_mode_configs_count
    );
    // These modes are compared with stock HayBox, so FGC gets the remap that stock has by default. Our
    // own default layout has a test in test_profiles.cpp.
    mode_configs[3].button_remapping_count = 1;
    mode_configs[3].button_remapping[0] = { BTN_RT4, BTN_LT1 };
    auto melee = std::make_shared<Melee20Button>();
    melee->SetConfig(mode_configs[0], default_config.melee_options);
    auto project_m = std::make_shared<ProjectM>();
    project_m->SetConfig(mode_configs[1], default_config.project_m_options);
    auto ultimate = std::make_shared<Ultimate>();
    ultimate->SetConfig(mode_configs[2]);
    auto fgc = std::make_shared<FgcMode>();
    fgc->SetConfig(mode_configs[3]);
    auto rivals = std::make_shared<RivalsOfAether>();
    rivals->SetConfig(mode_configs[4]);
    auto rivals_2 = std::make_shared<Rivals2>();
    rivals_2->SetConfig(mode_configs[5]);
    return {
        { "Melee", melee },   { "ProjectM", project_m }, { "Ultimate", ultimate },
        { "Rivals", rivals }, { "Rivals2", rivals_2 },   { "FGC", fgc },
    };
}

/**
 * @brief Bring a mode back to its starting state. Rivals 2 holds an angled tilt for 150 reports, so
 * what it outputs depends on what came before.
 */
inline void settle(ControllerMode &mode) {
    for (int i = 0; i < 200; i++) {
        OutputState outputs;
        mode.UpdateOutputs(InputState(), outputs);
    }
}

inline uint64_t hash_of_outputs(ControllerMode &mode) {
    settle(mode);
    Random random(5);
    uint64_t hash = 14695981039346656037ULL; // FNV-1a
    const auto add = [&hash](uint64_t value) { hash = (hash ^ value) * 1099511628211ULL; };

    for (int i = 0; i < 300000; i++) {
        InputState inputs;
        inputs.buttons = random.Buttons() & ~new_dpad_buttons;
        // Hold the modifiers often enough to see all of their combinations.
        if (random.Below(4) == 0)
            inputs.buttons |= held(BTN_LT1, BTN_LT2);
        if (random.Below(8) == 0) {
            inputs.nunchuk_connected = true;
            inputs.nunchuk_c = random.Below(2);
            inputs.nunchuk_z = random.Below(2);
            inputs.nunchuk_x = random.Next();
            inputs.nunchuk_y = random.Next();
        }
        OutputState outputs;
        mode.UpdateOutputs(inputs, outputs);
        add(outputs.buttons);
        for (uint8_t axis : outputs.analog_axes)
            add(axis);
    }
    return hash;
}
