// Changing the profile or the config while the controller is running.

#include "support/check.hpp"
#include "support/controller.hpp"

#include <map>

static bool Apply(Controller &controller, const Config &config) {
    return controller.Request(LINK_CMD_PREVIEW_CONFIG, encode(config)) == Bytes{ CMD_SUCCESS };
}

/** @brief Only custom mode 1, with every modifier that the config has room for */
static Config config_with_all_modifiers() {
    Config config = default_config;
    config.game_mode_configs[0] = GameModeConfig_init_zero;
    config.game_mode_configs[0].mode_id = MODE_CUSTOM;
    config.game_mode_configs[0].custom_mode_config = 1;

    config.custom_modes_count = 1;
    CustomModeConfig &mode = config.custom_modes[0];
    mode.stick_range = 100;
    mode.stick_direction_mappings_count = 2;
    mode.stick_direction_mappings[0] = BTN_LF1;
    mode.stick_direction_mappings[1] = BTN_LF2;
    mode.digital_button_mappings_count = 1;
    mode.digital_button_mappings[0] = BTN_RF1;
    mode.modifiers_count = 20;
    for (size_t i = 0; i < 20; i++) {
        AnalogModifier &modifier = mode.modifiers[i];
        modifier.buttons_count = 1;
        // The last one is on MB1, the rest on buttons that this test does not hold.
        modifier.buttons[0] = i == 19 ? BTN_MB1 : BTN_MB12;
        modifier.axis = AXIS_LSTICK_Y;
        modifier.multiplier = 0.5;
        modifier.combination_mode = COMBINATION_MODE_OVERRIDE;
    }
    mode.button_combo_mappings_count = 5;
    for (size_t i = 0; i < 5; i++) {
        mode.button_combo_mappings[i].buttons_count = 1;
        mode.button_combo_mappings[i].buttons[0] = i == 4 ? BTN_RF2 : BTN_MB12;
        mode.button_combo_mappings[i].digital_output = GP_B;
    }
    return config;
}

TEST(new_remapping_works_at_once) {
    Controller controller;
    controller.Hold(held(BTN_RF1));
    CHECK(controller.Outputs().b);
    CHECK(Apply(controller, config_with_remap(BTN_RF1, BTN_RT1)));
    CHECK(!controller.Outputs().b);
    CHECK(controller.Outputs().a);
}

TEST(stays_on_the_same_profile) {
    Controller controller;
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 3 }), Bytes{ CMD_SUCCESS });
    CHECK(Apply(controller, config_with_remap(BTN_RF1, BTN_RT1)));
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 3u);
    CHECK_EQ(controller.usb->CurrentGameMode()->GetConfig()->mode_id, MODE_ULTIMATE);
}

TEST(goes_to_the_default_profile_if_the_current_one_is_gone) {
    Controller controller;
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 6 });
    Config config = default_config;
    config.game_mode_configs_count = 3;
    config.communication_backend_configs[0].default_mode_config = 2; // XInput
    config.communication_backend_configs[2].default_mode_config = 1; // Switch
    CHECK(Apply(controller, config));
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 2u);
}

TEST(old_config_is_not_used_after_apply) {
    // The profile that is left behind may not stay in use with half of the new config.
    Controller controller;
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 6 });
    Config config = default_config;
    config.game_mode_configs_count = 1;
    for (size_t i = 0; i < config.communication_backend_configs_count; i++)
        config.communication_backend_configs[i].default_mode_config = 0;
    CHECK(Apply(controller, config));
    CHECK(controller.usb->CurrentGameMode() == nullptr);
    controller.Hold(held(BTN_RF1));
    CHECK_EQ(controller.Outputs().buttons, 0u);
}

TEST(new_profile_holds_work_and_old_ones_do_not) {
    Controller controller;
    const uint64_t old_hold = held(BTN_LT1, BTN_MB1, BTN_LF2); // Profile 3
    const uint64_t new_hold = held(BTN_RF7, BTN_RF8);
    Config config = default_config;
    config.game_mode_configs[2].activation_binding_count = 2;
    config.game_mode_configs[2].activation_binding[0] = BTN_RF7;
    config.game_mode_configs[2].activation_binding[1] = BTN_RF8;
    CHECK(Apply(controller, config));

    controller.Hold(old_hold);
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 1u);
    controller.Hold(new_hold);
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 3u);
}

TEST(profile_holds_work_after_activate_profile) {
    // select_mode() skips the profile it thinks is active, so it has to know about the change.
    Controller controller;
    controller.Hold(held(BTN_LT1, BTN_MB1, BTN_LF4));
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 1u);
    controller.Hold(0);
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 3 });
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 3u);
    controller.Hold(held(BTN_LT1, BTN_MB1, BTN_LF4));
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 1u);
}

TEST(socd_starts_fresh) {
    // With 2IP without reactivation, holding left, adding right and letting go of right locks left
    // out. A new config must not start with that lock.
    Controller controller;
    controller.Hold(held(BTN_LF3));
    controller.Hold(held(BTN_LF3, BTN_LF1));
    controller.Hold(held(BTN_LF3));
    CHECK_EQ(controller.Outputs().leftStickX, 128);
    CHECK(Apply(controller, config_with_remap(BTN_MB12, BTN_MB11)));
    CHECK(controller.Outputs().leftStickX < 128);
}

TEST(custom_mode_uses_all_twenty_modifiers) {
    // There used to be room for ten masks. The rest were written over the mode's other members.
    Controller controller(COMMS_BACKEND_XINPUT, config_with_all_modifiers());
    controller.Hold(held(BTN_LF1));
    const int full = abs(controller.Outputs().leftStickY - 128);
    controller.Hold(held(BTN_LF1, BTN_MB1));
    const int modified = abs(controller.Outputs().leftStickY - 128);
    CHECK_EQ(full, 100);
    CHECK_EQ(modified, 50);

    controller.Hold(held(BTN_RF1));
    CHECK_EQ(controller.Outputs().buttons, 1u << (GP_A - 1));
    controller.Hold(held(BTN_RF2));
    CHECK_EQ(controller.Outputs().buttons, 1u << (GP_B - 1));
}

TEST(custom_mode_masks_follow_a_new_config) {
    Controller controller(COMMS_BACKEND_XINPUT, config_with_all_modifiers());
    Config config = config_with_all_modifiers();
    config.custom_modes[0].modifiers[19].buttons[0] = BTN_MB2;
    config.custom_modes[0].button_combo_mappings[4].buttons[0] = BTN_RF3;
    CHECK(Apply(controller, config));

    controller.Hold(held(BTN_LF1, BTN_MB1));
    CHECK_EQ(abs(controller.Outputs().leftStickY - 128), 100);
    controller.Hold(held(BTN_LF1, BTN_MB2));
    CHECK_EQ(abs(controller.Outputs().leftStickY - 128), 50);
    controller.Hold(held(BTN_RF2));
    CHECK_EQ(controller.Outputs().buttons, 0u);
    controller.Hold(held(BTN_RF3));
    CHECK_EQ(controller.Outputs().buttons, 1u << (GP_B - 1));
}

TEST(keys_are_released_when_leaving_keyboard_mode) {
    Controller controller(COMMS_BACKEND_DINPUT);
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 7 }), Bytes{ CMD_SUCCESS });
    controller.Hold(held(BTN_RF1));
    CHECK_EQ(fake::keys_held_on_host.count(HID_KEY_H), 1u);

    // RF1 is still held.
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 1 }), Bytes{ CMD_SUCCESS });
    CHECK_EQ(fake::keys_held_on_host.size(), 0u);
    CHECK(controller.Outputs().b);
}

TEST(keys_are_released_when_their_mapping_changes) {
    Controller controller(COMMS_BACKEND_DINPUT);
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 7 });
    controller.Hold(held(BTN_RF1));

    Config config = default_config;
    for (ButtonToKeycodeMapping &mapping : config.keyboard_modes[0].buttons_to_keycodes) {
        if (mapping.button == BTN_RF1)
            mapping.keycode = HID_KEY_A;
        else if (mapping.button == BTN_LF4)
            mapping.keycode = HID_KEY_B;
    }
    CHECK(Apply(controller, config));
    CHECK(fake::keys_held_on_host == std::set<uint8_t>{ HID_KEY_A });
}

/* Keyboard profiles */

/** @brief Profile 7 is the default keyboard profile, with changes */
static Config config_with_keyboard(std::function<void(GameModeConfig &, KeyboardModeConfig &)> change) {
    Config config = default_config;
    change(config.game_mode_configs[6], config.keyboard_modes[0]);
    return config;
}

static std::set<uint8_t> keys_for(Controller &controller, uint64_t buttons) {
    controller.Hold(buttons);
    return fake::keys_held_on_host;
}

TEST(default_fighting_game_layout) {
    // The default layout. remapper/tests.html checks the page's copy.
    constexpr auto bit = [](DigitalOutput output) { return 1u << (output - 1); };
    const std::map<Button, uint32_t> layout = {
        { BTN_LF4, 0 },
        { BTN_LF3, bit(GP_DPAD_LEFT) },
        { BTN_LF2, bit(GP_DPAD_DOWN) },
        { BTN_LF1, bit(GP_DPAD_RIGHT) },
        { BTN_LT1, bit(GP_DPAD_UP) },
        { BTN_LT2, bit(GP_LSTICK_CLICK) },
        { BTN_LT3, bit(GP_HOME) },
        { BTN_MB1, bit(GP_START) },
        { BTN_RF1, bit(GP_A) },
        { BTN_RF2, bit(GP_B) },
        { BTN_RF3, bit(GP_RT) },
        { BTN_RF4, bit(GP_LT) },
        { BTN_RF5, bit(GP_X) },
        { BTN_RF6, bit(GP_Y) },
        { BTN_RF7, bit(GP_RB) },
        { BTN_RF8, bit(GP_LB) },
        { BTN_RT1, bit(GP_DPAD_UP) },
        { BTN_RT2, bit(GP_SELECT) },
        { BTN_RT3, 0 },
        { BTN_RT4, 0 },
        { BTN_RT5, 0 },
    };
    Controller controller;
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 4 }), Bytes{ CMD_SUCCESS });
    for (const auto &[button, output] : layout) {
        controller.Hold(held(button));
        CHECK_EQ(controller.Outputs().buttons, output);
        controller.Hold(0);
    }
    // Opposite directions follow the action, so Down and either Up button cancel out.
    for (uint64_t both : { held(BTN_LF2, BTN_LT1), held(BTN_LF2, BTN_RT1), held(BTN_LF3, BTN_LF1) }) {
        controller.Hold(both);
        CHECK_EQ(controller.Outputs().buttons, 0u);
        controller.Hold(0);
    }
    controller.Hold(held(BTN_LT1, BTN_RT1));
    CHECK_EQ(controller.Outputs().buttons, bit(GP_DPAD_UP));
}

TEST(default_keyboard_layout) {
    // The default layout, with key numbers from the USB HID usage tables. remapper/tests.html
    // checks the page's copy against the same numbers.
    const std::map<Button, uint8_t> layout = {
        { BTN_LF4, 0xE1 }, { BTN_LF3, 0x04 }, { BTN_LF2, 0x16 }, { BTN_LF1, 0x07 }, // L Shift, A, S, D
        { BTN_LT1, 0x1A }, { BTN_LT2, 0x27 }, { BTN_LT3, 0x37 }, { BTN_MB1, 0x29 }, // W, 0, period, Esc
        { BTN_RF5, 0x18 }, { BTN_RF6, 0x0C }, { BTN_RF7, 0x12 }, { BTN_RF8, 0x13 }, // U, I, O, P
        { BTN_RF1, 0x0B }, { BTN_RF2, 0x0D }, { BTN_RF3, 0x0E }, { BTN_RF4, 0x0F }, // H, J, K, L
        { BTN_RT4, 0x52 }, { BTN_RT3, 0x50 }, { BTN_RT5, 0x4F }, { BTN_RT2, 0x51 }, // Up, Left, Right, Down
        { BTN_RT1, 0x19 }, // V
    };
    Controller controller(COMMS_BACKEND_DINPUT);
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 7 });
    for (const auto &[button, key] : layout) {
        CHECK(keys_for(controller, held(button)) == std::set<uint8_t>{ key });
        CHECK(keys_for(controller, 0).empty());
    }
}

TEST(keyboard_pair_can_be_turned_off) {
    // LT1 and RT4, W and the Up arrow, are a pair in the default keyboard profile.
    const std::set<uint8_t> w = { 0x1A }, up = { 0x52 }, both = { 0x1A, 0x52 };
    Controller controller(COMMS_BACKEND_DINPUT);
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 7 });
    CHECK(keys_for(controller, held(BTN_LT1)) == w);
    CHECK(keys_for(controller, held(BTN_LT1, BTN_RT4)) == up);
    keys_for(controller, 0);
    // This is what the page's toggle writes.
    CHECK(Apply(controller, config_with_keyboard([](GameModeConfig &profile, KeyboardModeConfig &) {
        profile.socd_pairs[1].socd_type = SOCD_UNSPECIFIED;
    })));
    CHECK(keys_for(controller, held(BTN_LT1)) == w);
    CHECK(keys_for(controller, held(BTN_LT1, BTN_RT4)) == both);
}

TEST(keyboard_profile_obeys_remaps) {
    Controller controller(
        COMMS_BACKEND_DINPUT,
        config_with_keyboard([](GameModeConfig &profile, KeyboardModeConfig &) {
            profile.button_remapping_count = 2;
            profile.button_remapping[0] = { BTN_RF1, BTN_LF4 };
            profile.button_remapping[1] = { BTN_RF2, BTN_UNSPECIFIED };
        })
    );
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 7 });
    CHECK(keys_for(controller, held(BTN_RF1)) == std::set<uint8_t>{ HID_KEY_SHIFT_LEFT });
    CHECK(keys_for(controller, held(BTN_RF2)).empty());
    CHECK(keys_for(controller, held(BTN_RF3)) == std::set<uint8_t>{ HID_KEY_K });
}

TEST(keyboard_profile_obeys_socd) {
    // LF3 and LF1 are a pair where the last one pressed wins.
    Controller controller(COMMS_BACKEND_DINPUT);
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 7 });
    CHECK(keys_for(controller, held(BTN_LF3)) == std::set<uint8_t>{ HID_KEY_A });
    CHECK(keys_for(controller, held(BTN_LF3, BTN_LF1)) == std::set<uint8_t>{ HID_KEY_D });
    CHECK(keys_for(controller, held(BTN_LF3)) == std::set<uint8_t>{ HID_KEY_A });
}

TEST(key_is_held_while_any_of_its_buttons_is) {
    Controller controller(
        COMMS_BACKEND_DINPUT,
        config_with_keyboard([](GameModeConfig &, KeyboardModeConfig &keyboard) {
            keyboard.buttons_to_keycodes_count = 4;
            keyboard.buttons_to_keycodes[0] = { BTN_RF1, HID_KEY_A };
            keyboard.buttons_to_keycodes[1] = { BTN_RF2, HID_KEY_A };
            keyboard.buttons_to_keycodes[2] = { BTN_RF3, 0xE1 }; // Left shift
            keyboard.buttons_to_keycodes[3] = { BTN_RF4, 0xE1 };
        })
    );
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 7 });
    const std::set<uint8_t> a = { HID_KEY_A }, shift = { 0xE1 }, both = { HID_KEY_A, 0xE1 };
    CHECK(keys_for(controller, held(BTN_RF1)) == a);
    CHECK(keys_for(controller, held(BTN_RF1, BTN_RF2)) == a);
    CHECK(keys_for(controller, held(BTN_RF2)) == a);
    CHECK(keys_for(controller, held(BTN_RF3)) == shift);
    CHECK(keys_for(controller, held(BTN_RF4)) == shift);
    CHECK(keys_for(controller, held(BTN_RF1, BTN_RF4)) == both);
    CHECK(keys_for(controller, 0).empty());
}

/* Adding and removing profiles */

static size_t running_profile(Controller &controller) {
    const size_t profile = active_profile(controller.usb.get(), controller.config);
    // The host has to see the same position everywhere.
    CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[4], profile);
    CHECK_EQ(controller.Request(LINK_CMD_GET_INPUTS)[27], profile);
    return profile;
}

/** @brief Ten profiles, where number n is activated by the nth of these buttons */
static const Button profile_holds[10] = { BTN_LF1, BTN_LF2, BTN_LF3, BTN_LF4, BTN_RF1,
                                          BTN_RF2, BTN_RF3, BTN_RF4, BTN_RF5, BTN_RF6 };
static Config config_with_profiles(size_t count) {
    Config config = default_config;
    config.game_mode_configs_count = count;
    for (size_t i = 0; i < 10; i++) {
        GameModeConfig &profile = config.game_mode_configs[i];
        profile = i < count ? default_config.game_mode_configs[i % 6] : GameModeConfig{};
        if (i < count) {
            profile.activation_binding_count = 1;
            profile.activation_binding[0] = profile_holds[i];
        }
    }
    for (size_t i = 0; i < config.communication_backend_configs_count; i++)
        config.communication_backend_configs[i].default_mode_config = 1;
    return config;
}

TEST(number_of_profiles_can_change_while_running) {
    Controller controller(COMMS_BACKEND_XINPUT, config_with_profiles(3));
    for (size_t count : { 3, 10, 1, 7, 2, 10, 4 }) {
        const size_t before = running_profile(controller);
        CHECK(Apply(controller, config_with_profiles(count)));
        CHECK_EQ(running_profile(controller), before <= count ? before : 1);

        // Every profile that exists can be reached by its hold, and no other hold does anything.
        for (size_t i = 0; i < 10; i++) {
            const size_t current = running_profile(controller);
            controller.Hold(bit(profile_holds[i]));
            CHECK_EQ(running_profile(controller), i < count ? i + 1 : current);
            controller.Hold(0);
        }
        // Be on the last one, so that a smaller config has to leave it.
        CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { (uint8_t)count })[0], CMD_SUCCESS);
    }
}

TEST(removed_profile_falls_back_to_the_rule_for_usb) {
    // The first XInput rule needs a hold and starts in profile 2. With nothing held it is rule 3.
    Config config = config_with_profiles(3);
    config.communication_backend_configs[0] = { COMMS_BACKEND_XINPUT, 2, 1, { BTN_RF8 } };
    config.communication_backend_configs[2] = { COMMS_BACKEND_XINPUT, 3, 0, {} };
    config.default_usb_backend_config = 3;
    for (CommunicationBackendId backend : { COMMS_BACKEND_XINPUT, COMMS_BACKEND_DINPUT }) {
        Controller controller(backend, config_with_profiles(6));
        controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 6 });
        CHECK(Apply(controller, config));
        // That rule is not for DInput, so there the first DInput rule counts.
        CHECK_EQ(running_profile(controller), backend == COMMS_BACKEND_XINPUT ? 3u : 1u);
    }
}

TEST(profile_can_be_held_after_a_config_with_nothing_to_run) {
    // XInput cannot run a keyboard profile, and no rule here has a starting profile.
    Config config = config_with_profiles(2), unusable = config;
    for (Config *each : { &config, &unusable }) {
        for (size_t i = 0; i < each->communication_backend_configs_count; i++)
            each->communication_backend_configs[i].default_mode_config = 0;
    }
    unusable.game_mode_configs[0] = default_config.game_mode_configs[6];

    Controller controller(COMMS_BACKEND_XINPUT, config);
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 1 });
    CHECK(Apply(controller, unusable));
    CHECK_EQ(running_profile(controller), 0u);
    CHECK(Apply(controller, config));
    controller.Hold(bit(profile_holds[0]));
    CHECK_EQ(running_profile(controller), 1u);
}

/* Two profiles for the same game share one mode object */

static Config config_with_two_melee_layouts() {
    Config config = config_with_profiles(3);
    GameModeConfig &first = config.game_mode_configs[0], &second = config.game_mode_configs[2];
    second = first;
    first.button_remapping_count = 1;
    first.button_remapping[0] = { BTN_RF7, BTN_RT1 };
    first.activation_binding[0] = BTN_MB1;
    second.button_remapping_count = 1;
    second.button_remapping[0] = { BTN_RF8, BTN_RT1 };
    second.activation_binding[0] = BTN_LT2;
    // In the second layout, left and right cancel out instead of the last one winning.
    second.socd_pairs[0].socd_type = SOCD_NEUTRAL;
    return config;
}

TEST(two_layouts_for_one_game) {
    Controller controller(COMMS_BACKEND_XINPUT, config_with_two_melee_layouts());
    const uint64_t left_and_right = held(BTN_LF3, BTN_LF1);

    const auto check_layout = [&](size_t profile) {
        CHECK_EQ(running_profile(controller), profile);
        controller.Hold(held(BTN_RF7));
        CHECK_EQ((bool)controller.Outputs().a, profile == 1);
        CHECK_EQ(controller.Request(LINK_CMD_GET_INPUTS)[14] & 1, profile == 1); // Logical RT1
        controller.Hold(held(BTN_RF8));
        CHECK_EQ((bool)controller.Outputs().a, profile == 3);
        controller.Hold(held(BTN_LF3));
        controller.Hold(left_and_right);
        CHECK_EQ(controller.Outputs().leftStickX > 128, profile == 1);
        controller.Hold(0);
        CHECK_EQ(controller.Outputs().leftStickX, 128);
    };
    check_layout(1);
    for (int round = 0; round < 2; round++) {
        controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 3 });
        check_layout(3);
        controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 1 });
        check_layout(1);
        controller.Hold(held(BTN_LT2));
        check_layout(3);
        controller.Hold(held(BTN_MB1));
        check_layout(1);
    }
}

TEST(socd_state_does_not_cross_between_layouts) {
    Config config = config_with_two_melee_layouts();
    config.game_mode_configs[2].socd_pairs[0].socd_type = SOCD_2IP_NO_REAC;
    Controller controller(COMMS_BACKEND_XINPUT, config);
    // Lock left out in the first layout.
    controller.Hold(held(BTN_LF3));
    controller.Hold(held(BTN_LF3, BTN_LF1));
    controller.Hold(held(BTN_LF3));
    CHECK_EQ(controller.Outputs().leftStickX, 128);
    controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 3 });
    CHECK(controller.Outputs().leftStickX < 128);
}
