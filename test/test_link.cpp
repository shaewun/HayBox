// The device side of docs/PROTOCOL.md, on the wire.

#include "support/check.hpp"
#include "support/controller.hpp"
#include "support/random.hpp"

static const Bytes success = { CMD_SUCCESS };

static bool is_error(const Bytes &reply) {
    // The text has no NUL at the end, because the packet already says how long it is.
    return reply.size() > 1 && reply[0] == CMD_ERROR && reply.back() != 0;
}

static Bytes saved_config() {
    const Bytes &file = fake::flash.files["config.bin"];
    return Bytes(file.begin() + Persistence::config_offset, file.end());
}

static bool ends_with(const Bytes &wire, const Bytes &end) {
    return wire.size() >= end.size() && Bytes(wire.end() - end.size(), wire.end()) == end;
}

/* Framing and sharing the port */

TEST(protocol_vectors_on_the_wire) {
    Controller controller;
    // GET_LINK_INFO, with a saved config, XInput and profile 1.
    controller.LoopFor(20);
    CHECK_EQ(
        controller.RawExchange({ 0x02, 0x40, 0x00 }),
        (Bytes{ 0x00, 0x06, 0x41, 0x01, 0x02, 0x02, 0x01, 0x02, 0x40, 0x00 })
    );
    // ACTIVATE_PROFILE 3.
    CHECK_EQ(controller.RawExchange({ 0x03, 0x46, 0x03, 0x00 }), (Bytes{ 0x02, CMD_SUCCESS, 0x00 }));
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 3u);
    // GET_DEVICE_INFO.
    const Bytes device_info = controller.RawExchange({ 0x02, 0x01, 0x00 });
    DeviceInfo info = DeviceInfo_init_zero;
    const std::vector<Bytes> replies = packets_in(device_info);
    CHECK_EQ(replies.size(), 1u);
    CHECK_EQ(replies[0][0], CMD_SET_DEVICE_INFO);
    pb_istream_t stream = pb_istream_from_buffer(replies[0].data() + 1, replies[0].size() - 1);
    CHECK(pb_decode(&stream, DeviceInfo_fields, &info));
    CHECK_EQ(std::string(info.firmware_name), "HayBox");
    CHECK_EQ(std::string(info.firmware_version), "3.1.0");
    CHECK_EQ(std::string(info.device_name), "schism");
}

TEST(viewer_pauses_for_two_seconds_after_a_valid_packet) {
    Controller controller;
    controller.LoopFor(50);
    CHECK(Serial.to_host.size() > 100);
    CHECK(std::count(Serial.to_host.begin(), Serial.to_host.end(), '\n') >= 4);
    CHECK(std::count(Serial.to_host.begin(), Serial.to_host.end(), 0) == 0);

    controller.Request(LINK_CMD_GET_LINK_INFO);
    Serial.to_host.clear();
    controller.LoopFor(1980);
    CHECK_EQ(Serial.to_host, Bytes());

    // Another packet starts the two seconds over.
    controller.Request(LINK_CMD_GET_LINK_INFO);
    Serial.to_host.clear();
    controller.LoopFor(1980);
    CHECK_EQ(Serial.to_host, Bytes());
    controller.LoopFor(100);
    CHECK(Serial.to_host.size() >= 25);
    CHECK_EQ(Serial.to_host[24], '\n');
}

TEST(lone_zero_comes_before_the_first_reply_after_viewer_output) {
    Controller controller;
    controller.LoopFor(50);
    const Bytes request = frame({ LINK_CMD_ACTIVATE_PROFILE, 1 });
    const Bytes reply = frame(success);
    // Only the first of these two follows viewer lines.
    CHECK(ends_with(controller.RawExchange(request), Bytes{ 0 } + reply));
    CHECK_EQ(controller.RawExchange(request), reply);
    controller.LoopFor(2100);
    CHECK(ends_with(controller.RawExchange(request), Bytes{ 0 } + reply));
}

TEST(noise_gets_no_reply_and_does_not_stop_the_viewer) {
    Controller controller;
    const Bytes noise = { 0x00, 0x00, 'h', 'e', 'l', 'l', 'o', 0x00, 0x05, 0x01, 0x00 };
    controller.SendRaw(noise);
    Serial.to_host.clear();
    controller.LoopFor(100);
    CHECK_EQ(packets_in(Serial.to_host).size(), 0u);
    CHECK(Serial.to_host.size() > 200);
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 1 }), success);
}

TEST(two_requests_at_once_both_get_a_reply) {
    Controller controller;
    controller.SendRaw(frame({ LINK_CMD_ACTIVATE_PROFILE, 2 }) + frame({ LINK_CMD_GET_LINK_INFO }));
    controller.LoopFor(20);
    const std::vector<Bytes> replies = packets_in(Serial.to_host);
    CHECK_EQ(replies.size(), 2u);
    CHECK_EQ(replies[0], success);
    CHECK_EQ(replies[1][0], LINK_CMD_LINK_INFO);
    CHECK_EQ(replies[1][4], 2);
}

TEST(never_waits_and_moves_at_most_64_bytes_per_loop) {
    Controller controller;
    Random random(9);
    const Bytes request = Bytes{ LINK_CMD_PREVIEW_CONFIG } + encode(default_config);
    controller.SendRaw(frame(request) + frame({ LINK_CMD_GET_DEFAULT_CONFIG }));
    Serial.to_host.clear();
    controller.usb->reports = 0;
    int loops = 0;
    while (packets_in(Serial.to_host).size() < 2 && loops < 5000) {
        Serial.room = random.Below(100);
        const size_t waiting = Serial.to_device.size();
        const size_t sent = Serial.to_host.size();
        controller.Loop();
        loops++;
        CHECK(waiting - Serial.to_device.size() <= 64);
        CHECK(Serial.to_host.size() - sent <= 64);
    }
    CHECK_EQ(Serial.writes_that_would_wait, 0);
    CHECK(Serial.most_read_at_once <= 64);
    CHECK_EQ(packets_in(Serial.to_host).size(), 2u);
    CHECK(controller.usb->reports >= loops);
}

TEST(nothing_is_sent_while_the_host_has_the_port_closed) {
    Controller controller;
    Serial.host_has_port_open = false;
    controller.SendRaw(frame({ LINK_CMD_GET_LINK_INFO }));
    controller.LoopFor(10);
    CHECK_EQ(Serial.to_host, Bytes());
    // The reply is dropped after a while, and does not turn up in a later session.
    controller.LoopFor(3000);
    Serial.host_has_port_open = true;
    controller.LoopFor(20);
    CHECK_EQ(packets_in(Serial.to_host).size(), 0u);
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 1 }), success);
}

TEST(half_a_packet_is_forgotten_after_a_second) {
    Controller controller;
    const Bytes request = frame({ LINK_CMD_ACTIVATE_PROFILE, 3 });
    controller.SendRaw(Bytes(request.begin(), request.end() - 1));
    controller.LoopFor(500);
    // Slow is fine.
    CHECK_EQ(packets_in(controller.RawExchange({ 0x00 })).size(), 1u);
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 3u);

    // But a page that was closed halfway does not spoil the next request.
    controller.SendRaw(Bytes(request.begin(), request.end() - 1));
    controller.LoopFor(1100);
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 2 }), success);
    CHECK_EQ(active_profile(controller.usb.get(), controller.config), 2u);
}

TEST(reply_that_nobody_reads_is_cut_off_cleanly) {
    Controller controller;
    controller.Request(LINK_CMD_GET_LINK_INFO); // So that the viewer is quiet.
    Serial.to_host.clear();
    controller.SendRaw(frame({ LINK_CMD_GET_DEFAULT_CONFIG }));
    controller.LoopFor(3);
    CHECK(Serial.to_host.size() > 0);
    Serial.room = 0;
    controller.LoopFor(1100);
    Serial.room = 256;
    // The host sees half a reply, then a zero, then the new reply.
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 1 }), success);
    CHECK_EQ(packets_in(Serial.to_host).size(), 1u);
}

TEST(packet_that_is_too_long_gets_an_error) {
    Controller controller;
    const Config before = controller.config;
    // The largest allowed payload is read in full. This one is not a config.
    Bytes reply = controller.Request(
        LINK_CMD_PREVIEW_CONFIG,
        Bytes(ConfigManager::max_encoded_size, 0xFF)
    );
    CHECK(is_error(reply));
    CHECK(text_of(reply).find("Failed to decode config") == 0);

    reply = controller.Request(
        LINK_CMD_PREVIEW_CONFIG,
        Bytes(ConfigManager::max_encoded_size + 1, 0xFF)
    );
    CHECK_EQ(text_of(reply), "Packet is too long");
    CHECK(same_config(controller.config, before));
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 1 }), success);
}

TEST(random_packets_do_no_harm) {
    Controller controller;
    Random random(10);
    for (int i = 0; i < 3000; i++) {
        // Changed bytes in a real config get further than pure noise.
        Bytes payload = encode(default_config);
        for (uint32_t changes = 1 + random.Below(6); changes > 0; changes--)
            payload[random.Below(payload.size())] = random.Next();
        if (random.Below(4) == 0)
            payload.resize(random.Below(payload.size()));
        const uint8_t commands[] = { LINK_CMD_PREVIEW_CONFIG, CMD_SET_CONFIG };
        const Config before = controller.config;
        const Bytes before_saved = saved_config();
        const Bytes reply = controller.Request(commands[random.Below(2)], payload);
        CHECK(reply == success || is_error(reply));
        if (reply != success) {
            CHECK(memcmp(&controller.config, &before, sizeof(Config)) == 0);
            CHECK(saved_config() == before_saved);
        }
        controller.Hold(random.Buttons());
    }
}

/* Commands 1-8 */

TEST(get_config_returns_the_saved_bytes) {
    Controller controller(COMMS_BACKEND_XINPUT, config_with_remap(BTN_RF1, BTN_RT1));
    CHECK_EQ(
        controller.Request(CMD_GET_CONFIG),
        Bytes{ CMD_SET_CONFIG } + encode(config_with_remap(BTN_RF1, BTN_RT1))
    );
}

TEST(set_config_saves_and_applies) {
    for (CommunicationBackendId backend : { COMMS_BACKEND_XINPUT, COMMS_BACKEND_CONFIGURATOR }) {
        Controller controller(backend);
        // A field from a newer config.proto that this firmware does not know. It has to be kept.
        const Bytes sent = encode(config_with_remap(BTN_RF1, BTN_RT1)) + Bytes{ 0xF8, 0x07, 0x01 };
        CHECK_EQ(controller.Request(CMD_SET_CONFIG, sent), success);
        CHECK_EQ(saved_config(), sent);
        CHECK_EQ(controller.Request(CMD_GET_CONFIG), Bytes{ CMD_SET_CONFIG } + sent);
        CHECK(same_config(controller.config, config_with_remap(BTN_RF1, BTN_RT1)));

        controller.PlugIn(backend);
        CHECK(same_config(controller.config, config_with_remap(BTN_RF1, BTN_RT1)));
    }
}

TEST(failed_save_changes_nothing) {
    for (int steps = 0; steps < 4; steps++) {
        Controller controller;
        const Bytes saved_before = saved_config();
        fake::flash.steps_until_power_cut = steps;
        const Bytes reply =
            controller.Request(CMD_SET_CONFIG, encode(config_with_remap(BTN_RF1, BTN_RT1)));
        CHECK_EQ(text_of(reply), "Failed to save config to memory");
        CHECK(same_config(controller.config, default_config));
        CHECK_EQ(saved_config(), saved_before);
        CHECK_EQ(controller.Request(CMD_GET_CONFIG), Bytes{ CMD_SET_CONFIG } + saved_before);
    }
}

TEST(reboot_commands) {
    Controller controller;
    controller.SendRaw(frame({ CMD_REBOOT_FIRMWARE }));
    controller.LoopFor(5);
    CHECK_EQ(fake::firmware_reboots, 1);
    CHECK_EQ(fake::bootloader_reboots, 0);
    controller.SendRaw(frame({ CMD_REBOOT_BOOTLOADER }));
    controller.LoopFor(5);
    CHECK_EQ(fake::bootloader_reboots, 1);
}

TEST(unknown_command_gets_an_error) {
    Controller controller;
    for (int command : { 0, 2, 5, 6, 0x3F, 0x41, 0x43, 0x48, 0x49, 0xFF }) {
        CHECK_EQ(
            text_of(controller.Request(command)),
            "Unknown command ID: " + std::to_string(command)
        );
    }
}

/* Commands 0x40-0x48 */

TEST(inputs_payload) {
    Config config = default_config;
    config.game_mode_configs[0].button_remapping_count = 2;
    config.game_mode_configs[0].button_remapping[0] = { BTN_RF1, BTN_RT1 };
    config.game_mode_configs[0].button_remapping[1] = { BTN_LT3, BTN_UNSPECIFIED };
    Controller controller(COMMS_BACKEND_XINPUT, config);

    // Left and right together. SOCD must show in the outputs, but not in the logical buttons.
    controller.Hold(held(BTN_LF1));
    controller.Hold(held(BTN_RF1, BTN_LT3, BTN_LF1, BTN_LF3, BTN_MB1));
    const Bytes reply = controller.Request(LINK_CMD_GET_INPUTS);
    CHECK_EQ(reply.size(), 29u);
    CHECK_EQ(reply[0], LINK_CMD_INPUTS);

    const auto number = [&reply](size_t offset, size_t length) {
        uint64_t value = 0;
        for (size_t i = 0; i < length; i++)
            value |= (uint64_t)reply[1 + offset + i] << (8 * i);
        return value;
    };
    CHECK_EQ(number(0, 8), held(BTN_RF1, BTN_LT3, BTN_LF1, BTN_LF3, BTN_MB1));
    CHECK_EQ(number(8, 8), held(BTN_RT1, BTN_LF1, BTN_LF3, BTN_MB1));
    CHECK_EQ(number(16, 4), (1ULL << (GP_A - 1)) | (1ULL << (GP_START - 1)));
    CHECK_EQ(number(20, 1), 128u - 80u); // Left was pressed last, so it wins.
    CHECK_EQ(number(21, 1), 128u);
    CHECK_EQ(number(22, 1), 128u);
    CHECK_EQ(number(23, 1), 128u);
    CHECK_EQ(number(24, 1), 0u);
    CHECK_EQ(number(25, 1), 0u);
    CHECK_EQ(number(26, 1), 1u);

    const uint8_t counter = reply[28];
    for (int i = 1; i <= 300; i++)
        CHECK_EQ(controller.Request(LINK_CMD_GET_INPUTS)[28], (uint8_t)(counter + i));
}

TEST(preview_then_revert) {
    Controller controller;
    const Bytes saved_before = saved_config();
    const Config preview = config_with_remap(BTN_RF1, BTN_RT1);
    CHECK_EQ(controller.Request(LINK_CMD_PREVIEW_CONFIG, encode(preview)), success);
    CHECK(same_config(controller.config, preview));
    CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[2], 3); // Preview, valid saved config
    CHECK_EQ(saved_config(), saved_before);
    CHECK_EQ(controller.Request(CMD_GET_CONFIG), Bytes{ CMD_SET_CONFIG } + saved_before);

    CHECK_EQ(controller.Request(LINK_CMD_REVERT_CONFIG), success);
    CHECK(same_config(controller.config, default_config));
    CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[2], 2);
}

TEST(saving_ends_a_preview) {
    Controller controller;
    const Bytes preview = encode(config_with_remap(BTN_RF1, BTN_RT1));
    controller.Request(LINK_CMD_PREVIEW_CONFIG, preview);
    CHECK_EQ(controller.Request(CMD_SET_CONFIG, preview), success);
    CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[2], 2);
    CHECK_EQ(controller.Request(LINK_CMD_REVERT_CONFIG), success);
    CHECK(same_config(controller.config, config_with_remap(BTN_RF1, BTN_RT1)));
}

/** @brief Ten profiles, ten plug-in rules, five keyboard tables, and holds of the full length */
static Config config_at_the_limits() {
    Config config = default_config;
    config.game_mode_configs_count = 10;
    for (GameModeConfig &profile : config.game_mode_configs) {
        profile = default_config.game_mode_configs[6];
        memset(profile.name, 'x', 17);
        profile.activation_binding_count = 4;
        profile.activation_binding[3] = BTN_RT5;
    }
    config.communication_backend_configs_count = 10;
    for (CommunicationBackendConfig &rule : config.communication_backend_configs)
        rule = { COMMS_BACKEND_DINPUT, 10, 2, { BTN_RF1, BTN_RF2 } };
    config.keyboard_modes_count = 5;
    for (KeyboardModeConfig &keyboard : config.keyboard_modes)
        keyboard = default_config.keyboard_modes[0];
    return config;
}

TEST(config_at_the_limits_is_accepted) {
    Controller controller;
    const Config config = config_at_the_limits();
    CHECK_EQ(controller.Request(CMD_SET_CONFIG, encode(config)), success);
    CHECK(same_config(controller.config, config));
    CHECK_EQ(saved_config(), encode(config));
}

TEST(rectangle_corner_config_goes_through_unchanged) {
    // What the page does with a backup from the controller: preview, save, read back, compare.
    const Bytes encoded = rectangle_corner_config();
    for (CommunicationBackendId backend : { COMMS_BACKEND_XINPUT, COMMS_BACKEND_CONFIGURATOR }) {
        Controller controller(backend);
        CHECK_EQ(controller.Request(LINK_CMD_PREVIEW_CONFIG, encoded), success);
        CHECK_EQ(controller.Request(CMD_SET_CONFIG, encoded), success);
        CHECK_EQ(controller.Request(CMD_GET_CONFIG), Bytes{ CMD_SET_CONFIG } + encoded);
        CHECK_EQ(encode(controller.config), encoded);
    }
}

TEST(rejected_config_changes_nothing) {
    const auto broken = [](std::function<void(Config &)> change) {
        Config config = config_with_remap(BTN_RF1, BTN_RT1);
        change(config);
        return encode(config);
    };
    const Bytes good = encode(config_with_remap(BTN_RF1, BTN_RT1));
    const Bytes bad_configs[] = {
        // Damaged Protobuf, which decodes a good part before it fails.
        Bytes(good.begin(), good.end() - 1),
        good + Bytes{ 0x07 },
        // More game modes than there is room for.
        good + good,
        Bytes(),
        broken([](Config &c) { c.game_mode_configs_count = 0; }),
        broken([](Config &c) { c.communication_backend_configs_count = 0; }),
        broken([](Config &c) { c.default_backend_config = 9; }),
        broken([](Config &c) { c.communication_backend_configs[7].default_mode_config = 8; }),
        broken([](Config &c) { c.game_mode_configs[0].keyboard_mode_config = 1; }),
        broken([](Config &c) { c.game_mode_configs[0].custom_mode_config = 1; }),
        broken([](Config &c) { c.game_mode_configs[6].keyboard_mode_config = 2; }),
        broken([](Config &c) {
            c.game_mode_configs[0].mode_id = MODE_CUSTOM;
            c.game_mode_configs[0].custom_mode_config = 1;
        }),
        // Buttons that do not exist, in every place that has one.
        broken([](Config &c) { c.game_mode_configs[0].button_remapping[0].activates = (Button)61; }),
        broken([](Config &c) {
            c.game_mode_configs[0].button_remapping[0].physical_button = (Button)200;
        }),
        broken([](Config &c) { c.game_mode_configs[0].socd_pairs[3].button_dir2 = (Button)61; }),
        broken([](Config &c) { c.game_mode_configs[6].activation_binding[2] = (Button)61; }),
        broken([](Config &c) {
            c.communication_backend_configs[1].activation_binding[0] = (Button)61;
        }),
        broken([](Config &c) { c.keyboard_modes[0].buttons_to_keycodes[21].button = (Button)61; }),
        broken([](Config &c) {
            c.rgb_configs_count = 1;
            c.rgb_configs[0].button_colors_count = 1;
            c.rgb_configs[0].button_colors[0].button = (Button)61;
        }),
        broken([](Config &c) {
            c.custom_modes_count = 1;
            c.custom_modes[0].digital_button_mappings_count = 1;
            c.custom_modes[0].digital_button_mappings[0] = (Button)61;
        }),
        broken([](Config &c) {
            c.custom_modes_count = 1;
            c.custom_modes[0].stick_direction_mappings_count = 1;
            c.custom_modes[0].stick_direction_mappings[0] = (Button)61;
        }),
        broken([](Config &c) {
            c.custom_modes_count = 1;
            c.custom_modes[0].analog_trigger_mappings_count = 1;
            c.custom_modes[0].analog_trigger_mappings[0].button = (Button)61;
        }),
        broken([](Config &c) {
            c.custom_modes_count = 1;
            c.custom_modes[0].modifiers_count = 1;
            c.custom_modes[0].modifiers[0].buttons_count = 1;
            c.custom_modes[0].modifiers[0].buttons[0] = (Button)61;
        }),
        broken([](Config &c) {
            c.custom_modes_count = 1;
            c.custom_modes[0].button_combo_mappings_count = 1;
            c.custom_modes[0].button_combo_mappings[0].buttons_count = 1;
            c.custom_modes[0].button_combo_mappings[0].buttons[0] = (Button)61;
        }),
        // References that are not used until the next plug-in.
        broken([](Config &c) { c.default_usb_backend_config = 9; }),
        broken([](Config &c) { c.game_mode_configs[0].rgb_config = 1; }),
        // One more than fits of everything that has a limit in docs/PROTOCOL.md.
        encode(config_at_the_limits()) + Bytes{ 0x0A, 2, 0x08, MODE_MELEE },
        encode(config_at_the_limits()) + Bytes{ 0x12, 2, 0x08, COMMS_BACKEND_XINPUT },
        encode(config_at_the_limits()) + Bytes{ 0x22, 2, 0x08, 1 },
        good + Bytes{ 0x0A, 9, 0x08, MODE_MELEE, 0x2A, 5, 1, 2, 3, 4, 5 },
        good + Bytes{ 0x12, 7, 0x08, COMMS_BACKEND_XINPUT, 0x1A, 3, 1, 2, 3 },
        good + Bytes{ 0x0A, 22, 0x08, MODE_MELEE, 0x12, 18 } + Bytes(18, 'x'),
        // Outputs that do not exist.
        broken([](Config &c) {
            c.custom_modes_count = 1;
            c.custom_modes[0].button_combo_mappings_count = 1;
            c.custom_modes[0].button_combo_mappings[0].digital_output = (DigitalOutput)19;
        }),
        broken([](Config &c) {
            c.custom_modes_count = 1;
            c.custom_modes[0].modifiers_count = 1;
            c.custom_modes[0].modifiers[0].axis = (AnalogAxis)7;
        }),
    };

    for (CommunicationBackendId backend : { COMMS_BACKEND_XINPUT, COMMS_BACKEND_CONFIGURATOR }) {
        Controller controller(backend);
        const Bytes saved_before = saved_config();
        // Tell the running config apart from the saved one.
        const Config running = config_with_remap(BTN_RF2, BTN_RT2);
        CHECK_EQ(controller.Request(LINK_CMD_PREVIEW_CONFIG, encode(running)), success);
        const Config before = controller.config;

        for (const Bytes &bad : bad_configs) {
            for (uint8_t command : { (int)CMD_SET_CONFIG, (int)LINK_CMD_PREVIEW_CONFIG }) {
                const Bytes reply = controller.Request(command, bad);
                CHECK(is_error(reply));
                CHECK(memcmp(&controller.config, &before, sizeof(Config)) == 0);
                CHECK_EQ(saved_config(), saved_before);
                CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[2], 3);
            }
        }
        if (backend == COMMS_BACKEND_XINPUT) {
            controller.Hold(held(BTN_RF2));
            CHECK(!controller.Outputs().x);
            CHECK_EQ(active_profile(controller.usb.get(), controller.config), 1u);
        }
    }
}

TEST(activate_profile_rejects_what_cannot_run) {
    Controller controller(COMMS_BACKEND_XINPUT);
    CHECK_EQ(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 5 }), success);
    for (const Bytes &payload : { Bytes{ 0 }, Bytes{ 8 }, Bytes{ 255 }, Bytes{}, Bytes{ 1, 2 } })
        CHECK(is_error(controller.Request(LINK_CMD_ACTIVATE_PROFILE, payload)));
    // Profile 7 is the keyboard, which only works in DInput mode.
    CHECK(is_error(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 7 })));
    CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[4], 5);
    CHECK_EQ(controller.usb->CurrentGameMode()->GetConfig()->mode_id, MODE_RIVALS_OF_AETHER);

    Controller dinput(COMMS_BACKEND_DINPUT);
    CHECK_EQ(dinput.Request(LINK_CMD_ACTIVATE_PROFILE, { 7 }), success);
    const Bytes info = dinput.Request(LINK_CMD_GET_LINK_INFO);
    CHECK_EQ(info[3], COMMS_BACKEND_DINPUT);
    CHECK_EQ(info[4], 7);
}

TEST(default_config_is_sent_and_not_saved) {
    const Config other = config_with_remap(BTN_RF1, BTN_RT1);
    Controller controller(COMMS_BACKEND_XINPUT, other);
    CHECK_EQ(
        controller.Request(LINK_CMD_GET_DEFAULT_CONFIG),
        Bytes{ LINK_CMD_DEFAULT_CONFIG } + encode(default_config)
    );
    CHECK(same_config(controller.config, other));
    CHECK_EQ(saved_config(), encode(other));
    // And what it sends is accepted.
    CHECK_EQ(controller.Request(LINK_CMD_PREVIEW_CONFIG, encode(default_config)), success);
}

TEST(broken_saved_config_is_reported) {
    Controller controller;
    fake::flash.files["config.bin"].back() ^= 1;
    controller.PlugIn(COMMS_BACKEND_XINPUT);
    CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[2], 0);
    CHECK_EQ(text_of(controller.Request(CMD_GET_CONFIG)), "Config file is invalid");
    CHECK(is_error(controller.Request(LINK_CMD_REVERT_CONFIG)));
    CHECK(same_config(controller.config, default_config));

    // Saving a good one repairs it.
    CHECK_EQ(controller.Request(CMD_SET_CONFIG, encode(default_config)), success);
    CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[2], 2);
}

TEST(reports_keep_going_while_a_config_is_checked) {
    Controller controller;
    const Bytes request = frame(Bytes{ LINK_CMD_PREVIEW_CONFIG } + encode(default_config));
    controller.SendRaw(request);
    int most_reports_in_a_loop = 0;
    for (int i = 0; i < 50; i++) {
        controller.usb->reports = 0;
        controller.Loop();
        most_reports_in_a_loop = std::max(most_reports_in_a_loop, controller.usb->reports);
    }
    // The loop that has the end of the packet does all the decoding. The host can take a report every
    // millisecond, so it has to get the chance to at least this often.
    CHECK(most_reports_in_a_loop > 15);

    // When the host is not ready for one, sending would wait.
    controller.usb->ready = false;
    controller.SendRaw(request);
    for (int i = 0; i < 50; i++) {
        controller.usb->reports = 0;
        controller.Loop();
        CHECK_EQ(controller.usb->reports, 1);
    }
}

TEST(half_decoded_config_is_never_used_for_a_report) {
    Controller controller;
    controller.Hold(held(BTN_RF1));
    const Config before = controller.config;
    int reports_with_old_config = 0, reports_with_new_config = 0;
    controller.usb->on_report = [&] {
        const bool old_config = memcmp(&controller.config, &before, sizeof(Config)) == 0;
        reports_with_old_config += old_config;
        reports_with_new_config += !old_config;
        CHECK_EQ((bool)controller.Outputs().b, old_config);
        CHECK_EQ((bool)controller.Outputs().a, !old_config);
    };
    CHECK_EQ(
        controller.Request(
            LINK_CMD_PREVIEW_CONFIG,
            encode(config_with_remap(BTN_RF1, BTN_RT1))
        ),
        success
    );
    CHECK(reports_with_old_config > 15);
    CHECK(reports_with_new_config > 0);
    controller.usb->on_report = nullptr;
}

/* Configurator mode */

TEST(configurator_mode_has_no_profile) {
    Controller controller(COMMS_BACKEND_CONFIGURATOR);
    // No viewer here, so no zero in front either.
    CHECK_EQ(
        controller.RawExchange(frame({ LINK_CMD_GET_LINK_INFO })),
        frame({ 0x41, 0x01, 0x02, COMMS_BACKEND_CONFIGURATOR, 0x00, 0x00, 0x40 })
    );
    const uint64_t buttons = held(BTN_RF1, BTN_LT1, BTN_MB1, BTN_LF4);
    controller.Hold(buttons);
    const Bytes reply = controller.Request(LINK_CMD_GET_INPUTS);
    CHECK_EQ(reply.size(), 29u);
    CHECK_EQ(Bytes(reply.begin() + 1, reply.begin() + 9), Bytes(reply.begin() + 9, reply.begin() + 17));
    CHECK_EQ(
        Bytes(reply.begin() + 17, reply.end()),
        (Bytes{ 0, 0, 0, 0, 128, 128, 128, 128, 0, 0, 0, 0 })
    );
    CHECK(is_error(controller.Request(LINK_CMD_ACTIVATE_PROFILE, { 1 })));
}

TEST(preview_and_revert_work_in_configurator_mode) {
    Controller controller(COMMS_BACKEND_CONFIGURATOR);
    const Config preview = config_with_remap(BTN_RF1, BTN_RT1);
    CHECK_EQ(controller.Request(LINK_CMD_PREVIEW_CONFIG, encode(preview)), success);
    CHECK(same_config(controller.config, preview));
    CHECK_EQ(controller.Request(LINK_CMD_GET_LINK_INFO)[2], 3);
    CHECK_EQ(controller.Request(LINK_CMD_REVERT_CONFIG), success);
    CHECK(same_config(controller.config, default_config));
}
