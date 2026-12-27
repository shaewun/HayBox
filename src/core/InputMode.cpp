#include "core/InputMode.hpp"

#include "core/socd.hpp"
#include "core/state.hpp"
#include "util/state_util.hpp"

InputMode::InputMode() {}

GameModeConfig *InputMode::GetConfig() {
    return _config;
}

void InputMode::SetConfig(GameModeConfig &config) {
    _config = &config;

    // Everything worked out from the previous config has to go, even if the new config is at the
    // same address. SOCD state is stored by position, so it could belong to another pair now.
    for (socd::SocdState &socd_state : _socd_states) {
        socd_state = socd::SocdState();
    }
#ifndef __AVR__
    _remap_table.Build(config.button_remapping, config.button_remapping_count);
#endif
}

void InputMode::HandleSocd(InputState &inputs) {
    if (_config == nullptr) {
        return;
    }
    // Handle SOCD resolution for each SOCD button pair.
    for (size_t i = 0; i < _config->socd_pairs_count; i++) {
        const SocdPair &pair = _config->socd_pairs[i];
        switch (pair.socd_type) {
            case SOCD_NEUTRAL:
                socd::neutral(inputs, pair.button_dir1, pair.button_dir2);
                break;
            case SOCD_2IP:
                socd::second_input_priority(
                    inputs,
                    pair.button_dir1,
                    pair.button_dir2,
                    _socd_states[i]
                );
                break;
            case SOCD_2IP_NO_REAC:
                socd::second_input_priority_no_reactivation(
                    inputs,
                    pair.button_dir1,
                    pair.button_dir2,
                    _socd_states[i]
                );
                break;
            case SOCD_DIR1_PRIORITY:
                socd::dir1_priority(inputs, pair.button_dir1, pair.button_dir2);
                break;
            case SOCD_DIR2_PRIORITY:
                socd::dir1_priority(inputs, pair.button_dir2, pair.button_dir1);
                break;
            case SOCD_UNSPECIFIED:
            default:
                break;
        }
    }
}

uint64_t InputMode::RemapButtons(uint64_t physical_buttons) const {
#ifdef __AVR__
    if (_config == nullptr) {
        return physical_buttons;
    }
    return remap_by_list(
        physical_buttons,
        _config->button_remapping,
        _config->button_remapping_count
    );
#else
    return _remap_table.Apply(physical_buttons);
#endif
}

void InputMode::HandleRemap(const InputState &original_inputs, InputState &remapped_inputs) {
    remapped_inputs.buttons = RemapButtons(original_inputs.buttons);
}
