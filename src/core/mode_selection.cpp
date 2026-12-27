#include "core/mode_selection.hpp"

#include "core/state.hpp"
#include "modes/CustomControllerMode.hpp"
#include "modes/CustomKeyboardMode.hpp"
#include "modes/FgcMode.hpp"
#include "modes/Melee20Button.hpp"
#include "modes/ProjectM.hpp"
#include "modes/Rivals2.hpp"
#include "modes/RivalsOfAether.hpp"
#include "modes/Ultimate.hpp"
#include "util/config_util.hpp"
#include "util/state_util.hpp"

#include <config.pb.h>

Melee20Button melee_mode;
ProjectM projectm_mode;
Ultimate ultimate_mode;
FgcMode fgc_mode;
RivalsOfAether rivals_mode;
Rivals2 rivals2_mode;
CustomKeyboardMode keyboard_mode;
CustomControllerMode custom_mode;

uint64_t mode_activation_masks[10];

size_t current_mode_index = SIZE_MAX;

void set_mode(CommunicationBackend *backend, ControllerMode *mode) {
    // Delete keyboard mode in case one is set, so we don't end up getting both controller and
    // keyboard inputs. Release its keys first, because nothing sends keyboard reports after this and
    // the host would see them held forever.
    if (current_kb_mode != nullptr) {
        current_kb_mode->ReleaseAllKeys();
        current_kb_mode = nullptr;
    }

    // Set new controller mode.
    backend->SetGameMode(mode);
}

void set_mode(CommunicationBackend *backend, KeyboardMode *mode) {
    // Only DInputBackend supports keyboard modes.
    if (backend->BackendId() != COMMS_BACKEND_DINPUT) {
        return;
    }

    // Another keyboard profile may use other keys, so release those that are held now.
    if (current_kb_mode != nullptr) {
        current_kb_mode->ReleaseAllKeys();
    }

    // Delete and reassign current keyboard mode.
    current_kb_mode = mode;

    // Unset the current controller mode so backend only gives neutral inputs.
    backend->SetGameMode(mode);
}

bool can_run_profile(
    CommunicationBackend *backend,
    const GameModeConfig &mode_config,
    const Config &config
) {
    switch (mode_config.mode_id) {
        case MODE_MELEE:
        case MODE_PROJECT_M:
        case MODE_ULTIMATE:
        case MODE_FGC:
        case MODE_RIVALS_OF_AETHER:
        case MODE_RIVALS_2:
            return true;
        case MODE_KEYBOARD:
            return backend->BackendId() == COMMS_BACKEND_DINPUT &&
                   mode_config.keyboard_mode_config >= 1 &&
                   mode_config.keyboard_mode_config <= config.keyboard_modes_count;
        case MODE_CUSTOM:
            return mode_config.custom_mode_config >= 1 &&
                   mode_config.custom_mode_config <= config.custom_modes_count;
        case MODE_UNSPECIFIED:
        default:
            return false;
    }
}

void set_mode(CommunicationBackend *backend, GameModeConfig &mode_config, Config &config) {
    if (!can_run_profile(backend, mode_config, config)) {
        return;
    }

    switch (mode_config.mode_id) {
        case MODE_MELEE:
            melee_mode.SetConfig(mode_config, config.melee_options);
            set_mode(backend, &melee_mode);
            break;
        case MODE_PROJECT_M:
            projectm_mode.SetConfig(mode_config, config.project_m_options);
            set_mode(backend, &projectm_mode);
            break;
        case MODE_ULTIMATE:
            ultimate_mode.SetConfig(mode_config);
            set_mode(backend, &ultimate_mode);
            break;
        case MODE_FGC:
            fgc_mode.SetConfig(mode_config);
            set_mode(backend, &fgc_mode);
            break;
        case MODE_RIVALS_OF_AETHER:
            rivals_mode.SetConfig(mode_config);
            set_mode(backend, &rivals_mode);
            break;
        case MODE_RIVALS_2:
            rivals2_mode.SetConfig(mode_config);
            set_mode(backend, &rivals2_mode);
            break;
        case MODE_KEYBOARD:
            keyboard_mode.SetConfig(
                mode_config,
                config.keyboard_modes[mode_config.keyboard_mode_config - 1]
            );
            set_mode(backend, &keyboard_mode);
            break;
        case MODE_CUSTOM:
            custom_mode.SetConfig(
                mode_config,
                config.custom_modes[mode_config.custom_mode_config - 1]
            );
            set_mode(backend, &custom_mode);
            break;
        case MODE_UNSPECIFIED:
        default:
            break;
    }
}

// TODO: Maybe remove this overload in favour of looking up the gamemode outside of here using a
// config_utils function.
void set_mode(CommunicationBackend *backend, GameModeId mode_id, Config &config) {
    // In this overload we only know the mode id so we need to find a mode config that matches this
    // ID.
    for (size_t i = 0; i < config.game_mode_configs_count; i++) {
        GameModeConfig &mode = config.game_mode_configs[i];
        if (mode.mode_id == mode_id) {
            set_mode(backend, mode, config);
            return;
        }
    }
}

void select_mode(CommunicationBackend **backends, size_t backends_count, Config &config) {
    // TODO: Use a counter variable to only run the contents of this function every x iterations
    // rather than on every single poll.

    InputState &inputs = backends[0]->GetInputs();

    for (size_t i = 0; i < config.game_mode_configs_count; i++) {
        GameModeConfig &mode_config = config.game_mode_configs[i];
        if (all_buttons_held(inputs.buttons, mode_activation_masks[i]) && i != current_mode_index) {
            current_mode_index = i;
            for (size_t i = 0; i < backends_count; i++) {
                set_mode(backends[i], mode_config, config);
            }
            return;
        }
    }
}

void setup_mode_activation_bindings(const GameModeConfig *mode_configs, size_t mode_configs_count) {
    // Build bit masks for checking for matching button holds.
    for (size_t i = 0; i < mode_configs_count; i++) {
        mode_activation_masks[i] = make_button_mask(
            mode_configs[i].activation_binding,
            mode_configs[i].activation_binding_count
        );
    }
}

size_t active_profile(CommunicationBackend *backend, const Config &config) {
    InputMode *mode = backend->CurrentGameMode();
    if (mode == nullptr) {
        return 0;
    }
    const GameModeConfig *mode_config = mode->GetConfig();
    for (size_t i = 0; i < config.game_mode_configs_count; i++) {
        if (mode_config == &config.game_mode_configs[i]) {
            return i + 1;
        }
    }
    return 0;
}

bool activate_profile(
    CommunicationBackend **backends,
    size_t backends_count,
    Config &config,
    size_t profile
) {
    if (backends_count == 0 || profile < 1 || profile > config.game_mode_configs_count) {
        return false;
    }
    GameModeConfig &mode_config = config.game_mode_configs[profile - 1];
    if (!can_run_profile(backends[0], mode_config, config)) {
        return false;
    }

    for (size_t i = 0; i < backends_count; i++) {
        set_mode(backends[i], mode_config, config);
    }
    // Without this, select_mode() would ignore the button combo of the profile we came from.
    current_mode_index = profile - 1;
    return true;
}

// The profile that the plug-in rule for this connection starts in, or 0 for none.
static size_t starting_profile(CommunicationBackend *backend, const Config &config) {
    // Over USB with nothing held, this rule is used. It need not be the first of its type.
    const size_t usb_rule = config.default_usb_backend_config;
    if (usb_rule >= 1 && usb_rule <= config.communication_backend_configs_count &&
        config.communication_backend_configs[usb_rule - 1].backend_id == backend->BackendId()) {
        return config.communication_backend_configs[usb_rule - 1].default_mode_config;
    }
    return backend_config_from_id(
               backend->BackendId(),
               config.communication_backend_configs,
               config.communication_backend_configs_count
    )
        .default_mode_config;
}

void apply_config(
    CommunicationBackend **backends,
    size_t backends_count,
    Config &running_config,
    const Config &new_config
) {
    const size_t previous_profile =
        backends_count > 0 ? active_profile(backends[0], running_config) : 0;

    // Keys are released by keycode, so a key that is held while its mapping changes would otherwise
    // never be released.
    if (current_kb_mode != nullptr) {
        current_kb_mode->ReleaseAllKeys();
        current_kb_mode = nullptr;
    }
    // Detach the modes, so that none can keep running on a config it was not set up for.
    for (size_t i = 0; i < backends_count; i++) {
        backends[i]->SetGameMode(nullptr);
    }

    running_config = new_config;
    setup_mode_activation_bindings(
        running_config.game_mode_configs,
        running_config.game_mode_configs_count
    );
    current_mode_index = SIZE_MAX;

    if (backends_count == 0 ||
        activate_profile(backends, backends_count, running_config, previous_profile)) {
        return;
    }
    activate_profile(
        backends,
        backends_count,
        running_config,
        starting_profile(backends[0], running_config)
    );
}
