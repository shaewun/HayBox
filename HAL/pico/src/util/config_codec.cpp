#include "util/config_codec.hpp"

#include <pb_decode.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// How much to decode between two calls of keep_alive.
static constexpr size_t bytes_per_keep_alive = 32;

struct ErrorBuffer {
    char *text;
    size_t size;

    // Always returns false, so that checks can end with "return error.Set(...)".
    bool Set(const char *format, ...) const __attribute__((format(printf, 2, 3))) {
        va_list args;
        va_start(args, format);
        vsnprintf(text, size, format, args);
        va_end(args);
        return false;
    }
};

struct Reader {
    const uint8_t *next;
    size_t since_keep_alive;
    KeepAlive keep_alive;
};

static bool read_encoded(pb_istream_t *stream, pb_byte_t *buffer, size_t count) {
    Reader *reader = (Reader *)stream->state;
    memcpy(buffer, reader->next, count);
    reader->next += count;
    reader->since_keep_alive += count;
    if (reader->since_keep_alive >= bytes_per_keep_alive) {
        reader->since_keep_alive = 0;
        reader->keep_alive();
    }
    return true;
}

static bool are_buttons(const Button *buttons, size_t count) {
    for (size_t i = 0; i < count; i++) {
        if (buttons[i] > _Button_MAX) {
            return false;
        }
    }
    return true;
}

static bool is_valid_mode(const Config &config, size_t index, const ErrorBuffer &error) {
    const GameModeConfig &mode = config.game_mode_configs[index];
    const int number = index + 1;

    if (mode.keyboard_mode_config > 0 && mode.mode_id != MODE_KEYBOARD) {
        return error.Set(
            "keyboard_mode_id is set for game mode %d but mode_id is not MODE_KEYBOARD",
            number
        );
    }
    if (mode.custom_mode_config > 0 && mode.mode_id != MODE_CUSTOM) {
        return error.Set(
            "custom_mode_id is set for game mode %d but mode_id is not MODE_CUSTOM",
            number
        );
    }
    if (mode.keyboard_mode_config > config.keyboard_modes_count) {
        return error.Set(
            "Keyboard mode ID %d is for game mode %d but only %d keyboard modes are defined",
            mode.keyboard_mode_config,
            number,
            config.keyboard_modes_count
        );
    }
    if (mode.custom_mode_config > config.custom_modes_count) {
        return error.Set(
            "Custom mode ID %d is for game mode config %d but only %d custom modes are defined",
            (int)mode.custom_mode_config,
            number,
            config.custom_modes_count
        );
    }

    for (size_t i = 0; i < mode.button_remapping_count; i++) {
        const ButtonRemap &remap = mode.button_remapping[i];
        if (remap.physical_button > _Button_MAX || remap.activates > _Button_MAX) {
            return error.Set("Game mode %d remaps a button that does not exist", number);
        }
    }
    for (size_t i = 0; i < mode.socd_pairs_count; i++) {
        const SocdPair &pair = mode.socd_pairs[i];
        if (pair.button_dir1 > _Button_MAX || pair.button_dir2 > _Button_MAX) {
            return error.Set("Game mode %d has an SOCD button that does not exist", number);
        }
    }
    if (!are_buttons(mode.activation_binding, mode.activation_binding_count)) {
        return error.Set("Game mode %d is activated by a button that does not exist", number);
    }
    return true;
}

static bool is_valid_custom_mode(const Config &config, size_t index, const ErrorBuffer &error) {
    const CustomModeConfig &mode = config.custom_modes[index];

    bool valid = are_buttons(mode.digital_button_mappings, mode.digital_button_mappings_count) &&
                 are_buttons(mode.stick_direction_mappings, mode.stick_direction_mappings_count);
    for (size_t i = 0; i < mode.analog_trigger_mappings_count; i++) {
        valid = valid && are_buttons(&mode.analog_trigger_mappings[i].button, 1);
    }
    for (size_t i = 0; i < mode.modifiers_count; i++) {
        valid = valid && are_buttons(mode.modifiers[i].buttons, mode.modifiers[i].buttons_count);
    }
    for (size_t i = 0; i < mode.button_combo_mappings_count; i++) {
        const ButtonComboMapping &combo = mode.button_combo_mappings[i];
        valid = valid && are_buttons(combo.buttons, combo.buttons_count);
    }
    if (!valid) {
        return error.Set("Custom mode %d uses a button that does not exist", (int)index + 1);
    }

    for (size_t i = 0; i < mode.button_combo_mappings_count; i++) {
        valid = valid && mode.button_combo_mappings[i].digital_output <= _DigitalOutput_MAX;
    }
    for (size_t i = 0; i < mode.modifiers_count; i++) {
        valid = valid && mode.modifiers[i].axis <= _AnalogAxis_MAX;
    }
    return valid || error.Set("Custom mode %d has an output that does not exist", (int)index + 1);
}

/*
 * The button and output checks matter for more than tidiness. Those IDs are used as shift distances
 * and array indexes on every report, so one that is out of range would corrupt memory.
 */
static bool is_valid_config(
    const Config &config,
    const ErrorBuffer &error,
    const KeepAlive &keep_alive
) {
    // An empty or cut off message is still well-formed Protobuf, but it would leave the controller
    // without anything to run.
    if (config.game_mode_configs_count == 0) {
        return error.Set("Config has no game modes");
    }
    if (config.communication_backend_configs_count == 0) {
        return error.Set("Config has no communication backends");
    }

    if (config.default_backend_config > config.communication_backend_configs_count) {
        return error.Set(
            "Default backend ID is %d but only %d backend configs are defined",
            config.default_backend_config,
            config.communication_backend_configs_count
        );
    }
    for (size_t i = 0; i < config.communication_backend_configs_count; i++) {
        const CommunicationBackendConfig &backend = config.communication_backend_configs[i];
        if (backend.default_mode_config > config.game_mode_configs_count) {
            return error.Set(
                "Default mode ID is %d for backend %d but only %d modes are defined",
                backend.default_mode_config,
                (int)i + 1,
                config.game_mode_configs_count
            );
        }
        if (!are_buttons(backend.activation_binding, backend.activation_binding_count)) {
            return error.Set("Backend %d is activated by a button that does not exist", (int)i + 1);
        }
    }

    for (size_t i = 0; i < config.game_mode_configs_count; i++) {
        keep_alive();
        if (!is_valid_mode(config, i, error)) {
            return false;
        }
    }
    for (size_t i = 0; i < config.custom_modes_count; i++) {
        keep_alive();
        if (!is_valid_custom_mode(config, i, error)) {
            return false;
        }
    }
    for (size_t i = 0; i < config.keyboard_modes_count; i++) {
        keep_alive();
        const KeyboardModeConfig &keyboard = config.keyboard_modes[i];
        for (size_t j = 0; j < keyboard.buttons_to_keycodes_count; j++) {
            if (keyboard.buttons_to_keycodes[j].button > _Button_MAX) {
                return error.Set(
                    "Keyboard mode %d uses a button that does not exist",
                    (int)i + 1
                );
            }
        }
    }
    for (size_t i = 0; i < config.rgb_configs_count; i++) {
        keep_alive();
        const RgbConfig &rgb = config.rgb_configs[i];
        for (size_t j = 0; j < rgb.button_colors_count; j++) {
            if (rgb.button_colors[j].button > _Button_MAX) {
                return error.Set("RGB config %d colors a button that does not exist", (int)i + 1);
            }
        }
    }
    keep_alive();
    return true;
}

bool decode_config(
    const uint8_t *encoded,
    size_t encoded_length,
    Config &config,
    char *error,
    size_t error_size,
    KeepAlive keep_alive
) {
    const ErrorBuffer error_buffer = { error, error_size };

    // All defaults are zero. Reset first, so that the config is replaced rather than merged.
    memset(&config, 0, sizeof(config));

    Reader reader = { encoded, 0, keep_alive };
    pb_istream_t istream = PB_ISTREAM_EMPTY;
    istream.callback = &read_encoded;
    istream.state = &reader;
    istream.bytes_left = encoded_length;
    if (!pb_decode(&istream, Config_fields, &config)) {
        return error_buffer.Set("Failed to decode config: %s", PB_GET_ERROR(&istream));
    }

    return is_valid_config(config, error_buffer, keep_alive);
}

bool check_references(const Config &config, char *error, size_t error_size) {
    const ErrorBuffer error_buffer = { error, error_size };

    if (config.default_usb_backend_config > config.communication_backend_configs_count) {
        return error_buffer.Set(
            "Default USB backend ID is %d but only %d backend configs are defined",
            config.default_usb_backend_config,
            config.communication_backend_configs_count
        );
    }
    for (size_t i = 0; i < config.game_mode_configs_count; i++) {
        if (config.game_mode_configs[i].rgb_config > config.rgb_configs_count) {
            return error_buffer.Set(
                "RGB config ID %d is for game mode %d but only %d RGB configs are defined",
                config.game_mode_configs[i].rgb_config,
                (int)i + 1,
                config.rgb_configs_count
            );
        }
    }
    return true;
}
