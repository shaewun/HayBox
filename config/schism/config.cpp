#include "comms/RemapperDrive.hpp"
#include "comms/backend_init.hpp"
#include "config_defaults.hpp"
#include "core/CommunicationBackend.hpp"
#include "core/KeyboardMode.hpp"
#include "core/Persistence.hpp"
#include "core/mode_selection.hpp"
#include "core/pinout.hpp"
#include "core/state.hpp"
#include "input/DebouncedGpioButtonInput.hpp"
#include "input/Pca9671Input.hpp"
#include "reboot.hpp"
#include "stdlib.hpp"
#include "util/state_util.hpp"

#include <config.pb.h>

Config config = default_config;

constexpr GpioButtonMapping button_mappings[] = {
    {BTN_LF1,  27},
    { BTN_LF2, 26},
    { BTN_LF3, 19},
    { BTN_LF4, 18},

    { BTN_LT1, 3 },
    { BTN_LT2, 2 },
    { BTN_LT3, 0 },

    { BTN_MB1, 1 },
};
const size_t button_count = sizeof(button_mappings) / sizeof(GpioButtonMapping);

constexpr Pca9671ButtonMapping expander_button_mappings[] = {
    {BTN_RT1,  14},
    { BTN_RT2, 15},
    { BTN_RT3, 13},
    { BTN_RT4, 11},
    { BTN_RT5, 12},

    { BTN_RF1, 7 },
    { BTN_RF2, 3 },
    { BTN_RF3, 4 },
    { BTN_RF4, 6 },

    { BTN_RF5, 0 },
    { BTN_RF6, 1 },
    { BTN_RF7, 2 },
    { BTN_RF8, 5 },
};
const size_t expander_button_count =
    sizeof(expander_button_mappings) / sizeof(Pca9671ButtonMapping);

/*
 * Hold this button on plugin to reboot into the bootloader.
 *
 * The check runs before the I/O expander is scanned, in case that scan crashes. So the button has to
 * be on GPIO, unlike RT2, which other controllers use for this. It also must not be a plugin hold
 * that selects a communication backend.
 */
constexpr Button bootloader_button = BTN_LT3;

constexpr bool is_gpio_button(Button button) {
    for (const GpioButtonMapping &mapping : button_mappings) {
        if (mapping.button == button) {
            return true;
        }
    }
    return false;
}

constexpr bool is_backend_hold(Button button) {
    for (const CommunicationBackendConfig &backend : default_config.communication_backend_configs) {
        for (Button hold : backend.activation_binding) {
            if (hold == button) {
                return true;
            }
        }
    }
    return false;
}

static_assert(is_gpio_button(bootloader_button), "Expander buttons are not scanned yet");
static_assert(!is_backend_hold(bootloader_button), "This button already selects a backend");

/*
 * Hold only this button on plugin to open the remapper page from the controller itself.
 *
 * In the default config it selects SNES, which the Schism has no wires for.
 */
constexpr Button remapper_button = BTN_LT2;
static_assert(remapper_button != bootloader_button);

/** @brief Whether a plugin rule needs this one button and works on a Schism */
static bool is_used_by_plugin_rule(Button button) {
    for (size_t i = 0; i < config.communication_backend_configs_count; i++) {
        const CommunicationBackendConfig &rule = config.communication_backend_configs[i];
        const uint64_t hold =
            make_button_mask(rule.activation_binding, rule.activation_binding_count);
        if (hold == make_button_mask(&button, 1) && rule.backend_id != COMMS_BACKEND_NES &&
            rule.backend_id != COMMS_BACKEND_SNES) {
            return true;
        }
    }
    return false;
}

static bool wants_remapper(const InputState &inputs) {
    return inputs.buttons == make_button_mask(&remapper_button, 1) &&
           !is_used_by_plugin_rule(remapper_button);
}

/*
 * The remapper runs next to normal play over DInput, because that has a link for the page and can run
 * every profile, keyboard ones included. It starts in the profile that USB normally starts in.
 */
static void select_remapper_backend(
    CommunicationBackendConfig &backend_config,
    const InputState &,
    Config &config
) {
    CommunicationBackendConfig usual = CommunicationBackendConfig_init_zero;
    get_usb_backend_config_default(usual, config);
    backend_config.backend_id = COMMS_BACKEND_DINPUT;
    backend_config.default_mode_config =
        usual.default_mode_config > 0 ? usual.default_mode_config : 1;
}

static void init_remapper_backend(
    CommunicationBackend *&primary_backend,
    CommunicationBackendId backend_id,
    InputState &inputs,
    InputSource **input_sources,
    size_t input_source_count,
    Config &config,
    const Pinout &pinout
) {
    init_primary_backend_default(
        primary_backend,
        backend_id,
        inputs,
        input_sources,
        input_source_count,
        config,
        pinout
    );
    remapper_drive::begin();
}

// How often to try the I/O expander on plugin, 1 ms apart.
constexpr int expander_startup_scans = 5;

DebouncedGpioButtonInput<button_count> gpio_input(button_mappings);
Pca9671Input expander_input(expander_button_mappings, expander_button_count, Wire, 20, 21);

const Pinout pinout = {
    .joybus_data = 28,
    .mux = -1,
    .nunchuk_detect = -1,
    .nunchuk_sda = -1,
    .nunchuk_scl = -1,
};

CommunicationBackend **backends = nullptr;
size_t backend_count;
KeyboardMode *current_kb_mode = nullptr;

void setup() {
    static InputState inputs;

    // Create GPIO input source and use it to read button states for checking button holds.
    gpio_input.UpdateInputs(inputs);

    // Check bootsel button hold as early as possible for safety.
    if (get_button(inputs.buttons, bootloader_button)) {
        reboot_bootloader();
    }

    // Also scan I/O expander for inputs, but after the bootloader check in case it causes a crash.
    // If its first reads fail, a right hand button that is held on plugin would be missed, so try a
    // few times. Do not wait for an answer: the left half has to work with the right one unplugged.
    for (int i = 0; i < expander_startup_scans; i++) {
        expander_input.UpdateInputs(inputs);
        delay(1);
    }

    // Turn on LED to indicate firmware booted.
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    gpio_put(PICO_DEFAULT_LED_PIN, 1);

    // Attempt to load config, or write default config to flash if none was ever saved.
    persistence.LoadOrCreateConfig(config);

    // Create array of input sources to be used.
    static InputSource *input_sources[] = {};
    size_t input_source_count = sizeof(input_sources) / sizeof(InputSource *);

    remapper_drive::offered = true;
    const bool open_remapper = wants_remapper(inputs);
    backend_count = initialize_backends(
        backends,
        inputs,
        input_sources,
        input_source_count,
        config,
        pinout,
        open_remapper ? select_remapper_backend : get_backend_config_default,
        get_usb_backend_config_default,
        detect_console,
        init_secondary_backends_default,
        open_remapper ? init_remapper_backend : init_primary_backend_default
    );

    setup_mode_activation_bindings(config.game_mode_configs, config.game_mode_configs_count);
}

void loop() {
    select_mode(backends, backend_count, config);

    for (size_t i = 0; i < backend_count; i++) {
        backends[i]->SendReport();
    }

    if (current_kb_mode != nullptr) {
        current_kb_mode->SendReport(backends[0]->GetInputs());
    }
}

/* Button inputs are read from the second core */

void setup1() {
    while (backends == nullptr) {
        tight_loop_contents();
    }
}

void loop1() {
    if (backends != nullptr) {
        InputState &inputs = backends[0]->GetInputs();
        gpio_input.UpdateInputs(inputs);
        expander_input.UpdateInputs(inputs);
    }
}
