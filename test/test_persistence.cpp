#include "support/check.hpp"
#include "support/controller.hpp"
#include "util/config_codec.hpp"

#include <CRC32.h>

static const char file_name[] = "config.bin";

/** @brief A config file in the format of stock HayBox: length, CRC-32, Protobuf */
static Bytes config_file(const Bytes &encoded) {
    CRC32 crc;
    for (uint8_t byte : encoded)
        crc.update(byte);
    Bytes file;
    for (uint32_t value : { (uint32_t)encoded.size(), crc.finalize() }) {
        for (int i = 0; i < 4; i++)
            file.push_back(value >> (8 * i));
    }
    return file + encoded;
}

static bool load(Config &config) {
    return persistence.LoadConfig(config);
}

TEST(file_format_is_that_of_stock_haybox) {
    fake::reset();
    Config config = config_with_remap(BTN_RF1, BTN_RT1);
    CHECK(persistence.SaveConfig(config));
    CHECK_EQ(fake::flash.files[file_name], config_file(encode(config)));
    CHECK_EQ(fake::flash.files.size(), 1u);

    Config loaded = default_config;
    CHECK(load(loaded));
    CHECK(same_config(loaded, config));
}

TEST(failed_load_leaves_the_config_alone) {
    // Decoding writes into its target before it fails, and setup() then saved that half config.
    const Bytes good = encode(config_with_remap(BTN_RF1, BTN_RT1));
    Bytes bad_ending = good;
    bad_ending.back() = 0x80; // The last value never ends.
    bad_ending.push_back(0x80);
    Bytes wrong_crc = config_file(good);
    wrong_crc.back() ^= 1;
    Bytes cut_off = config_file(good);
    cut_off.resize(cut_off.size() / 2);

    for (const Bytes &file : { config_file(bad_ending), wrong_crc, cut_off, Bytes{ 1, 2 }, Bytes() }) {
        fake::reset();
        fake::flash.files[file_name] = file;
        Config config = default_config;
        CHECK(!load(config));
        CHECK(memcmp(&config, &default_config, sizeof(Config)) == 0);

        // Not even defaults may replace it. It could be from newer firmware, or worth repairing.
        CHECK(!persistence.LoadOrCreateConfig(config));
        CHECK_EQ(fake::flash.files[file_name], file);
        CHECK(same_config(config, default_config));
    }
}

TEST(config_that_cannot_run_is_not_loaded) {
    Config broken = default_config;
    broken.communication_backend_configs[0].default_mode_config = 9;
    fake::reset();
    persistence.SaveConfig(broken);
    Config config = default_config;
    CHECK(!load(config));
    CHECK(same_config(config, default_config));
}

TEST(defaults_are_saved_the_first_time) {
    fake::reset();
    Config config = default_config;
    CHECK(!persistence.LoadOrCreateConfig(config));
    CHECK_EQ(fake::flash.files[file_name], config_file(encode(default_config)));
    CHECK(persistence.LoadOrCreateConfig(config));
}

TEST(every_default_survives_saving_and_loading) {
    // Protobuf leaves out what it is not told about: a list without its _count, or options without
    // their has_ flag. Those defaults work until the first restart, and then they are gone.
    fake::reset();
    persistence.SaveConfig(const_cast<Config &>(default_config));
    static Config loaded;
    CHECK(load(loaded));

    const uint8_t *expected = (const uint8_t *)&default_config, *actual = (const uint8_t *)&loaded;
    for (size_t i = 0; i < sizeof(Config); i++) {
        if (actual[i] != expected[i]) {
            const std::string at = "a default is lost at byte " + std::to_string(i) + " of Config: ";
            check::fail(__FILE__, __LINE__, at + std::to_string(expected[i]));
        }
    }
    CHECK(loaded.project_m_options.true_z_press);
    CHECK_EQ(loaded.communication_backend_configs[4].activation_binding_count, 1);
}

TEST(stored_config_with_a_harmless_mistake_still_loads) {
    // A new config with these is refused, but losing a stored one over them would be worse.
    Config stored = config_with_remap(BTN_RF1, BTN_RT1);
    stored.default_usb_backend_config = 9;
    stored.game_mode_configs[0].rgb_config = 1;
    fake::reset();
    persistence.SaveConfig(stored);
    Config config = default_config;
    CHECK(load(config));
    CHECK(same_config(config, stored));

    Controller controller(COMMS_BACKEND_XINPUT, stored);
    CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[2], 2);
    CHECK_EQ(controller.Request(LINK_CMD_REVERT_CONFIG), Bytes{ CMD_SUCCESS });
    CHECK_EQ(controller.Request(LINK_CMD_PREVIEW_CONFIG, encode(stored))[0], CMD_ERROR);
    CHECK_EQ(controller.Request(CMD_SET_CONFIG, encode(stored))[0], CMD_ERROR);
}

TEST(losing_power_while_saving_keeps_the_old_or_the_new_config) {
    const Config old_config = config_with_remap(BTN_RF1, BTN_RT1);
    const Config new_config = config_with_remap(BTN_RF2, BTN_RT2);
    int saves_that_failed = 0;
    for (int steps = 0; steps < 10; steps++) {
        fake::reset();
        persistence.SaveConfig(const_cast<Config &>(old_config));
        fake::flash.steps_until_power_cut = steps;
        const bool saved = persistence.SaveConfig(const_cast<Config &>(new_config));
        saves_that_failed += !saved;

        // Plug it in again.
        fake::flash.steps_until_power_cut = -1;
        Config config = default_config;
        CHECK(load(config));
        CHECK(same_config(config, saved ? new_config : old_config));

        // Whatever the failed save left behind is not in the way of the next one.
        CHECK(persistence.SaveConfig(const_cast<Config &>(new_config)));
        CHECK(load(config));
        CHECK(same_config(config, new_config));
        CHECK_EQ(fake::flash.files.size(), 1u);
    }
    // Open, two writes and a rename.
    CHECK_EQ(saves_that_failed, 4);
}

TEST(largest_possible_config_fits) {
    // Everything filled in with the values that take the most bytes.
    static Config config;
    memset(&config, 0, sizeof(config));
    config.game_mode_configs_count = 10;
    for (GameModeConfig &mode : config.game_mode_configs) {
        mode.mode_id = MODE_CUSTOM;
        memset(mode.name, 'x', sizeof(mode.name) - 1);
        mode.custom_mode_config = 5;
        mode.rgb_config = 255;
        mode.socd_pairs_count = 10;
        for (SocdPair &pair : mode.socd_pairs)
            pair = { BTN_MB12, BTN_MB12, SOCD_DIR2_PRIORITY };
        mode.button_remapping_count = 60;
        for (ButtonRemap &remap : mode.button_remapping)
            remap = { BTN_MB12, BTN_MB12 };
        mode.activation_binding_count = 4;
        for (Button &button : mode.activation_binding)
            button = BTN_MB12;
    }
    config.communication_backend_configs_count = 10;
    for (CommunicationBackendConfig &backend : config.communication_backend_configs) {
        backend = { COMMS_BACKEND_CONFIGURATOR, 10, 2, { BTN_MB12, BTN_MB12 } };
    }
    config.custom_modes_count = 5;
    for (CustomModeConfig &mode : config.custom_modes) {
        mode.id = 255;
        mode.stick_range = 255;
        mode.digital_button_mappings_count = 18;
        for (Button &button : mode.digital_button_mappings)
            button = BTN_MB12;
        mode.stick_direction_mappings_count = 8;
        for (Button &button : mode.stick_direction_mappings)
            button = BTN_MB12;
        mode.analog_trigger_mappings_count = 4;
        for (AnalogTriggerMapping &trigger : mode.analog_trigger_mappings)
            trigger = { BTN_MB12, TRIGGER_RT, 255 };
        mode.modifiers_count = 20;
        for (AnalogModifier &modifier : mode.modifiers) {
            modifier = { 3,   { BTN_MB12, BTN_MB12, BTN_MB12 }, AXIS_RTRIGGER,
                         0.3f, COMBINATION_MODE_COMPOUND };
        }
        mode.button_combo_mappings_count = 5;
        for (ButtonComboMapping &combo : mode.button_combo_mappings)
            combo = { 3, { BTN_MB12, BTN_MB12, BTN_MB12 }, GP_RSTICK_CLICK };
    }
    config.keyboard_modes_count = 5;
    for (KeyboardModeConfig &mode : config.keyboard_modes) {
        mode.id = 255;
        mode.buttons_to_keycodes_count = 60;
        for (ButtonToKeycodeMapping &mapping : mode.buttons_to_keycodes)
            mapping = { BTN_MB12, 255 };
    }
    config.rgb_configs_count = 10;
    for (RgbConfig &rgb : config.rgb_configs) {
        rgb.button_colors_count = 60;
        for (ButtonToColorMapping &mapping : rgb.button_colors)
            mapping = { BTN_MB12, 0xFFFFFFFF };
        rgb.speed = 255;
    }
    config.default_backend_config = 10;
    config.default_usb_backend_config = 10;
    config.rgb_brightness = 255;

    const Bytes encoded = encode(config);
    std::cout << "  the largest config is " << encoded.size() << " bytes\n";
    CHECK(encoded.size() > 15000);
    CHECK(encoded.size() + 200 < ConfigManager::max_encoded_size);

    fake::reset();
    CHECK(persistence.SaveConfig(config));
    static Config loaded;
    CHECK(load(loaded));
    CHECK(same_config(loaded, config));
}
