// The real board config of the Schism from plug-in onwards, with fake pins, expander and backends.

#include "../config/schism/config.cpp"

#include "support/check.hpp"
#include "support/controller.hpp"

#include <fstream>
#include <iterator>
#include <sys/wait.h>
#include <unistd.h>

static CommunicationBackendId detected_console;
CommunicationBackendId detect_console(const Pinout &) {
    return detected_console;
}

// On the real board this never returns, so leave setup() here as well.
struct RebootedToBootloader {};
void reboot_bootloader() {
    throw RebootedToBootloader();
}
void reboot_firmware() {}

struct PlugIn {
    uint64_t held = 0;
    // What it is plugged into. XInput stands for any USB host.
    CommunicationBackendId into = COMMS_BACKEND_XINPUT;
    // How many reads of the right half fail. -1 means that it is unplugged.
    int failed_reads = 0;
};

static void hold(uint64_t buttons) {
    for (const GpioButtonMapping &mapping : button_mappings)
        fake::pin_is_grounded[mapping.pin] = buttons & bit(mapping.button);
    fake::expander_bits_held = 0;
    for (const Pca9671ButtonMapping &mapping : expander_button_mappings) {
        if (buttons & bit(mapping.button))
            fake::expander_bits_held |= 1 << mapping.bit;
    }
}

/** @brief Let both cores run for a while */
static void run_for(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i++) {
        loop1();
        loop();
        fake::now_ms++;
    }
}

/**
 * @brief Plug in the controller, and check something while it has power.
 *
 * This happens in a process of its own, because setup() is only ever called once per power-up.
 * @param check_rebooted Whether it went to the bootloader instead of starting
 */
static void plug_in(const PlugIn &plug, std::function<void(bool rebooted)> check) {
    std::cout.flush();
    const pid_t child = fork();
    if (child == 0) {
        check::failures = 0;
        fake::now_ms = 1000;
        hold(plug.held);
        detected_console = plug.into;
        fake::expander_reads_to_fail = plug.failed_reads;
        bool rebooted = false;
        try {
            setup();
        } catch (RebootedToBootloader) {
            rebooted = true;
        }
        check(rebooted);
        std::cout.flush();
        _exit(check::failures > 0);
    }
    int status = 0;
    waitpid(child, &status, 0);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static size_t running_profile() {
    return active_profile(backends[0], config);
}

/** @brief Plug in, and check which connection and profile it starts with */
static void check_start(const PlugIn &plug, CommunicationBackendId backend, size_t profile) {
    plug_in(plug, [&](bool rebooted) {
        CHECK(!rebooted);
        CHECK_EQ(backends[0]->BackendId(), backend);
        CHECK_EQ(running_profile(), profile);
        // Only over USB does the link run, next to the backend that sends the reports.
        const bool has_link = backend == COMMS_BACKEND_DINPUT || backend == COMMS_BACKEND_XINPUT;
        CHECK_EQ(backend_count, has_link ? 2u : 1u);
    });
}

static void save(const Config &saved) {
    fake::flash = fake::Flash();
    persistence.SaveConfig(const_cast<Config &>(saved));
}

TEST(every_button_is_wired_once) {
    uint64_t buttons = 0;
    for (const GpioButtonMapping &mapping : button_mappings) {
        CHECK(!(buttons & bit(mapping.button)));
        buttons |= bit(mapping.button);
    }
    for (const Pca9671ButtonMapping &mapping : expander_button_mappings) {
        CHECK(!(buttons & bit(mapping.button)));
        buttons |= bit(mapping.button);
    }
    // LF1-LF4, RF1-RF8, LT1-LT3, RT1-RT5, MB1, as listed in docs/PROTOCOL.md.
    CHECK_EQ(buttons, 0xFULL | 0xFFULL << 16 | 0x7ULL << 32 | 0x1FULL << 40 | 1ULL << 48);
}

/* Bootloader hold */

TEST(holding_lt3_goes_to_the_bootloader) {
    for (int failed_reads : { 0, -1 }) {
        plug_in({ held(BTN_LT3), COMMS_BACKEND_XINPUT, failed_reads }, [](bool rebooted) {
            CHECK(rebooted);
            CHECK(backends == nullptr);
            // This has to work even if the I/O expander makes the firmware hang.
            CHECK_EQ(fake::expander_reads, 0);
        });
    }
}

TEST(no_other_hold_goes_to_the_bootloader) {
    for (int button = BTN_LF1; button <= _Button_MAX; button++) {
        if (button != BTN_LT3)
            plug_in({ bit((Button)button) }, [](bool rebooted) { CHECK(!rebooted); });
    }
}

/* Plug-in rules */

TEST(default_plug_in_holds) {
    save(default_config);
    check_start({}, COMMS_BACKEND_XINPUT, 1);
    check_start({ held(BTN_RF3) }, COMMS_BACKEND_DINPUT, 1);
    check_start({ held(BTN_RF2) }, COMMS_BACKEND_NINTENDO_SWITCH, 3);
    // This hold used to do nothing, because its button count was missing from the defaults.
    check_start({ held(BTN_RT3) }, COMMS_BACKEND_N64, 1);
    check_start({ held(BTN_LT1) }, COMMS_BACKEND_NES, 1);
    // LT2 is SNES on other controllers. See the remapper tests below.
    check_start({ held(BTN_LT2) }, COMMS_BACKEND_DINPUT, 1);
    check_start({ held(BTN_MB1) }, COMMS_BACKEND_CONFIGURATOR, 0);
}

TEST(consoles_are_detected_with_nothing_held) {
    save(default_config);
    for (CommunicationBackendId console :
         { COMMS_BACKEND_GAMECUBE, COMMS_BACKEND_N64, COMMS_BACKEND_NES, COMMS_BACKEND_SNES })
        check_start({ 0, console }, console, 1);
}

TEST(default_plug_in_holds_do_not_overlap) {
    // Two rules on one button would make the second one unreachable.
    uint64_t used = held(bootloader_button);
    for (size_t i = 0; i < default_config.communication_backend_configs_count; i++) {
        const CommunicationBackendConfig &rule = default_config.communication_backend_configs[i];
        for (Button button : rule.activation_binding) {
            if (button == BTN_UNSPECIFIED)
                continue;
            CHECK(!(used & bit(button)));
            used |= bit(button);
        }
    }
}

/** @brief Three GameCube rules and two XInput ones, each with its own profile */
static Config config_with_shared_connections() {
    Config config = default_config;
    config.communication_backend_configs_count = 6;
    CommunicationBackendConfig *rules = config.communication_backend_configs;
    rules[0] = { COMMS_BACKEND_XINPUT, 4, 1, { BTN_RF8 } };
    // The hold that is part of the next one comes after it.
    rules[1] = { COMMS_BACKEND_GAMECUBE, 2, 2, { BTN_RF6, BTN_RF7 } };
    rules[2] = { COMMS_BACKEND_GAMECUBE, 3, 1, { BTN_RF6 } };
    rules[3] = { COMMS_BACKEND_GAMECUBE, 5, 0, {} };
    rules[4] = { COMMS_BACKEND_XINPUT, 6, 0, {} };
    rules[5] = { COMMS_BACKEND_CONFIGURATOR, 0, 1, { BTN_MB1 } };
    config.default_backend_config = 4;
    config.default_usb_backend_config = 5;
    return config;
}

TEST(rules_that_share_a_connection_use_their_own_profile) {
    save(config_with_shared_connections());
    for (CommunicationBackendId into : { COMMS_BACKEND_GAMECUBE, COMMS_BACKEND_XINPUT }) {
        check_start({ held(BTN_RF8), into }, COMMS_BACKEND_XINPUT, 4);
        check_start({ held(BTN_RF6), into }, COMMS_BACKEND_GAMECUBE, 3);
        check_start({ held(BTN_RF6, BTN_RF7), into }, COMMS_BACKEND_GAMECUBE, 2);
        // Half of a hold is not a hold.
        check_start({ held(BTN_RF7), COMMS_BACKEND_XINPUT }, COMMS_BACKEND_XINPUT, 6);
    }
    check_start({ 0, COMMS_BACKEND_XINPUT }, COMMS_BACKEND_XINPUT, 6);
}

TEST(detected_console_uses_the_first_rule_of_its_type) {
    // Even if that rule has a hold, and nothing is held.
    save(config_with_shared_connections());
    check_start({ 0, COMMS_BACKEND_GAMECUBE }, COMMS_BACKEND_GAMECUBE, 2);
}

/* The remapper on the controller itself */

static bool shows_drive() {
    return Adafruit_USBD_MSC::plugged_in != nullptr;
}

static void check_drive(const PlugIn &plug, bool expected) {
    plug_in(plug, [&](bool) { CHECK_EQ(shows_drive(), expected); });
}

TEST(only_lt2_alone_shows_the_remapper_drive) {
    save(default_config);
    check_drive({ held(BTN_LT2) }, true);
    // With the right half unplugged as well, and whatever is on the other end of the cable.
    check_drive({ held(BTN_LT2), COMMS_BACKEND_XINPUT, -1 }, true);
    check_drive({ held(BTN_LT2), COMMS_BACKEND_GAMECUBE }, true);

    check_drive({}, false);
    check_drive({ 0, COMMS_BACKEND_GAMECUBE }, false);
    // Only buttons that are wired: any other would leave LT2 held by itself.
    const auto check_with = [](Button button) {
        if (button == BTN_LT2)
            return;
        check_drive({ bit(button) }, false);
        check_drive({ held(BTN_LT2) | bit(button) }, false);
    };
    for (const GpioButtonMapping &mapping : button_mappings)
        check_with(mapping.button);
    for (const Pca9671ButtonMapping &mapping : expander_button_mappings)
        check_with(mapping.button);
}

TEST(remapper_drive_leaves_a_hold_that_someone_chose_alone) {
    Config config = default_config;
    CommunicationBackendConfig *rules = config.communication_backend_configs;
    config.communication_backend_configs_count = 3;
    rules[0] = { COMMS_BACKEND_XINPUT, 1, 0, {} };
    rules[1] = { COMMS_BACKEND_NINTENDO_SWITCH, 3, 2, { BTN_LT2, BTN_RF2 } };
    rules[2] = { COMMS_BACKEND_GAMECUBE, 2, 1, { BTN_LT2 } };
    config.default_backend_config = config.default_usb_backend_config = 1;
    save(config);
    check_start({ held(BTN_LT2) }, COMMS_BACKEND_GAMECUBE, 2);
    check_drive({ held(BTN_LT2) }, false);

    // A longer hold with LT2 in it does not take the single button away.
    config.communication_backend_configs_count = 2;
    save(config);
    check_start({ held(BTN_LT2, BTN_RF2) }, COMMS_BACKEND_NINTENDO_SWITCH, 3);
    check_drive({ held(BTN_LT2, BTN_RF2) }, false);
    check_drive({ held(BTN_LT2) }, true);
}

TEST(remapper_starts_in_the_usual_usb_profile) {
    save(config_with_shared_connections());
    check_start({ held(BTN_LT2) }, COMMS_BACKEND_DINPUT, 6);

    Config config = default_config;
    config.default_usb_backend_config = 0;
    save(config);
    check_start({ held(BTN_LT2) }, COMMS_BACKEND_DINPUT, 1);
}

TEST(remapper_drive_works_with_the_config_that_rectangle_corner_saved) {
    fake::flash = fake::Flash();
    const Bytes encoded = rectangle_corner_config();
    CHECK(persistence.SaveEncoded(encoded.data(), encoded.size()));
    check_drive({ held(BTN_LT2) }, true);
}

TEST(page_can_talk_to_the_controller_while_the_drive_is_there) {
    save(default_config);
    plug_in({ held(BTN_LT2) }, [](bool) {
        CHECK(shows_drive());
        hold(0);
        run_for(20);
        Serial.to_host.clear();
        for (uint8_t byte : { 0x00, 0x02, 0x40, 0x00 }) // GET_LINK_INFO
            Serial.to_device.push_back(byte);
        run_for(20);
        const auto packets = packets_in(Serial.to_host);
        CHECK_EQ(packets.size(), 1u);
        // Link version 1, a saved config and the drive, DInput, profile 1.
        CHECK(packets.size() == 1 && Bytes(packets[0].begin(), packets[0].begin() + 5) ==
                                         (Bytes{ 0x41, 1, 2 | 4, COMMS_BACKEND_DINPUT, 1 }));
    });
}

/** @brief Find the page like a host does: from the boot sector, through the FAT */
static std::string page_on_drive(const Bytes &disk) {
    const auto u16 = [&](size_t at) { return disk[at] | disk[at + 1] << 8; };
    const size_t sector_size = u16(11), cluster_size = disk[13] * sector_size;
    const size_t fat = u16(14) * sector_size;
    const size_t root = fat + disk[16] * u16(22) * sector_size;
    const size_t data = root + u16(17) * 32;
    for (size_t entry = root; entry < data && disk[entry] != 0; entry += 32) {
        if (memcmp(&disk[entry], "REMAPPERHTM", 11) != 0)
            continue;
        std::string page;
        for (size_t cluster = u16(entry + 26); cluster < 0xFF8;) {
            const size_t at = data + (cluster - 2) * cluster_size;
            if (cluster < 2 || at + cluster_size > disk.size())
                return "";
            page.append(disk.begin() + at, disk.begin() + at + cluster_size);
            const int pair = u16(fat + cluster * 3 / 2);
            cluster = cluster % 2 ? pair >> 4 : pair & 0xFFF;
        }
        page.resize(u16(entry + 28) | u16(entry + 30) << 16);
        return page;
    }
    return "";
}

TEST(remapper_drive_holds_the_page_and_is_read_only) {
    save(default_config);
    plug_in({ held(BTN_LT2) }, [](bool) {
        const Adafruit_USBD_MSC &drive = *Adafruit_USBD_MSC::plugged_in;
        CHECK(drive.ready);
        CHECK(!drive.writable());
        CHECK_EQ(drive.block_size, 512);

        // Start from garbage, so that a sector that is not filled in shows up.
        Bytes disk(drive.block_count * drive.block_size, 0xAA);
        for (uint32_t block = 0; block < drive.block_count; block++)
            CHECK_EQ(drive.read(block, &disk[block * 512], 512), 512);
        CHECK_EQ(disk.back(), 0);

        std::ifstream file(REMAPPER_PAGE, std::ios::binary);
        std::string page((std::istreambuf_iterator<char>(file)), {});
        page.erase(std::remove(page.begin(), page.end(), '\r'), page.end());
        CHECK(page.size() > 100000);
        CHECK(page_on_drive(disk) == page);

        // Past the end, and the largest sector number there is.
        uint8_t sector[512];
        CHECK_EQ(drive.read(drive.block_count, sector, 512), -1);
        CHECK_EQ(drive.read(UINT32_MAX, sector, 512), -1);
        CHECK_EQ(drive.write(0, sector, 512), -1);
    });
}

/* The right half */

TEST(starts_normally_with_the_right_half_unplugged) {
    save(default_config);
    const auto unplugged = [](uint64_t buttons) {
        return PlugIn{ buttons, COMMS_BACKEND_XINPUT, -1 };
    };
    check_start(unplugged(0), COMMS_BACKEND_XINPUT, 1);
    check_start(unplugged(held(BTN_LT1)), COMMS_BACKEND_NES, 1);
    check_start(unplugged(held(BTN_MB1)), COMMS_BACKEND_CONFIGURATOR, 0);

    plug_in(unplugged(0), [](bool) {
        const uint32_t started_at = fake::now_ms;
        CHECK(started_at <= 1000 + 10);

        // The left hand works alone.
        run_for(200);
        CHECK_EQ(backends[0]->GetInputs().buttons, 0u);
        hold(held(BTN_LF1, BTN_RF1));
        run_for(200);
        CHECK_EQ(backends[0]->GetInputs().buttons, held(BTN_LF1));
        CHECK(backends[0]->GetOutputs().leftStickX > 128);

        // Plug in the right half.
        fake::expander_reads_to_fail = 0;
        run_for(5);
        CHECK_EQ(backends[0]->GetInputs().buttons, held(BTN_LF1, BTN_RF1));
        CHECK(backends[0]->GetOutputs().b);

        // And pull it out again while a button is held.
        fake::expander_reads_to_fail = -1;
        run_for(200);
        CHECK_EQ(backends[0]->GetInputs().buttons, held(BTN_LF1));
        CHECK_EQ(running_profile(), 1u);
    });
}

TEST(right_hand_hold_is_seen_if_the_first_reads_fail) {
    save(default_config);
    for (int failed_reads = 0; failed_reads <= 4; failed_reads++) {
        check_start({ held(BTN_RF3), COMMS_BACKEND_XINPUT, failed_reads }, COMMS_BACKEND_DINPUT, 1);
        check_start({ 0, COMMS_BACKEND_XINPUT, failed_reads }, COMMS_BACKEND_XINPUT, 1);
    }
}

/* What other firmware left in flash */

TEST(starts_with_the_config_that_rectangle_corner_saved) {
    fake::flash = fake::Flash();
    Config saved = Config_init_zero;
    const Bytes encoded = rectangle_corner_config();
    CHECK(persistence.SaveEncoded(encoded.data(), encoded.size()));
    const auto files_before = fake::flash.files;

    pb_istream_t stream = pb_istream_from_buffer(encoded.data(), encoded.size());
    CHECK(pb_decode(&stream, Config_fields, &saved));
    plug_in({}, [&](bool rebooted) {
        CHECK(!rebooted);
        CHECK(fake::flash.files == files_before);
        CHECK_EQ(encode(config), encoded);
        CHECK_EQ(backends[0]->BackendId(), COMMS_BACKEND_XINPUT);
        CHECK_EQ(running_profile(), 1u);
        run_for(20);
        hold(held(BTN_RF1));
        run_for(20);
        CHECK(backends[0]->GetOutputs().b);
    });
    check_start({ held(BTN_RF2) }, COMMS_BACKEND_NINTENDO_SWITCH, 3);
}

TEST(starts_on_defaults_and_keeps_a_config_it_cannot_read) {
    save(default_config);
    fake::flash.files["config.bin"].back() ^= 1;
    const auto files_before = fake::flash.files;
    plug_in({}, [&](bool rebooted) {
        CHECK(!rebooted);
        CHECK(fake::flash.files == files_before);
        CHECK_EQ(running_profile(), 1u);
        CHECK(same_config(config, default_config));
    });
}
