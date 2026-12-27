#include "mode_outputs.hpp"
#include "support/check.hpp"

#include <map>

static const std::vector<const char *> modes_with_new_dpad = {
    "Melee", "ProjectM", "Ultimate", "Rivals", "Rivals2",
};

constexpr uint32_t output_bit(DigitalOutput output) {
    return 1UL << (output - 1);
}

static const struct {
    Button c_stick, menu;
    uint32_t dpad;
} dpad_directions[] = {
    { BTN_RT4, BTN_MB4, output_bit(GP_DPAD_UP) },
    { BTN_RT2, BTN_MB5, output_bit(GP_DPAD_DOWN) },
    { BTN_RT3, BTN_MB6, output_bit(GP_DPAD_LEFT) },
    { BTN_RT5, BTN_MB7, output_bit(GP_DPAD_RIGHT) },
};
static const uint64_t c_stick_buttons = held(BTN_RT2, BTN_RT3, BTN_RT4, BTN_RT5);

static OutputState outputs_for(ControllerMode &mode, uint64_t buttons) {
    InputState inputs;
    inputs.buttons = buttons;
    OutputState outputs;
    mode.UpdateOutputs(inputs, outputs);
    return outputs;
}

/** @brief What a mode outputs for a series of inputs, starting from rest */
static std::vector<OutputState> outputs_for_all(
    ControllerMode &mode,
    const std::vector<uint64_t> &series
) {
    settle(mode);
    std::vector<OutputState> outputs;
    for (uint64_t buttons : series)
        outputs.push_back(outputs_for(mode, buttons));
    return outputs;
}

static Bytes axes(const OutputState &outputs) {
    return Bytes(outputs.analog_axes, outputs.analog_axes + sizeof(outputs.analog_axes));
}

/** @brief The modes that have the new D-pad controls, without SOCD, which remembers earlier inputs */
struct Modes {
    std::vector<GameModeConfig> configs;
    std::map<std::string, std::shared_ptr<ControllerMode>> modes;

    Modes() {
        for (const NamedMode &named : make_modes(configs))
            modes[named.name] = named.mode;
        for (GameModeConfig &config : configs)
            config.socd_pairs_count = 0;
    }
    ControllerMode &operator[](const char *name) { return *modes.at(name); }
};

TEST(outputs_without_the_new_buttons_are_those_of_stock_haybox) {
    // Printed by print_mode_outputs.cpp, compiled against stock HayBox v3.1.0.
    const std::map<std::string, uint64_t> stock = {
#include "stock_mode_outputs.inc"
    };
    std::vector<GameModeConfig> configs;
    for (const NamedMode &named : make_modes(configs)) {
        const uint64_t hash = hash_of_outputs(*named.mode);
        if (hash != stock.at(named.name))
            check::fail(__FILE__, __LINE__, std::string(named.name) + " differs from stock HayBox");
    }
}

TEST(lt3_with_a_c_stick_button_is_a_dpad_direction) {
    Modes modes;
    for (const char *name : modes_with_new_dpad) {
        for (const auto &direction : dpad_directions) {
            const OutputState outputs =
                outputs_for(modes[name], held(BTN_LT3, direction.c_stick));
            CHECK_EQ(outputs.buttons, direction.dpad);
            CHECK_EQ(axes(outputs), axes(outputs_for(modes[name], 0)));
        }
        CHECK_EQ(outputs_for(modes[name], held(BTN_LT3)).buttons, 0u);
    }
}

TEST(mb4_to_mb7_are_dpad_directions) {
    Modes modes;
    for (const char *name : modes_with_new_dpad) {
        for (const auto &direction : dpad_directions) {
            const OutputState outputs = outputs_for(modes[name], held(direction.menu));
            CHECK_EQ(outputs.buttons, direction.dpad);
            CHECK_EQ(axes(outputs), axes(outputs_for(modes[name], 0)));
        }
    }
}

TEST(mod_x_and_mod_y_still_make_the_dpad_layer) {
    Modes modes;
    for (const char *name : modes_with_new_dpad) {
        for (const auto &direction : dpad_directions) {
            const OutputState outputs =
                outputs_for(modes[name], held(BTN_LT1, BTN_LT2, direction.c_stick));
            CHECK_EQ(outputs.buttons, direction.dpad);
            CHECK_EQ(outputs.rightStickX, 128);
            CHECK_EQ(outputs.rightStickY, 128);
        }
    }
}

TEST(up_b_angles_do_not_change_in_the_lt3_layer) {
    // Up + right with a modifier is an up-B angle, and each C-stick button picks a different one.
    Modes modes;
    for (const char *name : modes_with_new_dpad) {
        int angles_that_c_stick_changes = 0;
        for (Button modifier : { BTN_LT1, BTN_LT2 }) {
            const uint64_t up_b = held(modifier, BTN_LF1, BTN_RF4);
            const OutputState plain = outputs_for(modes[name], up_b);
            for (const auto &direction : dpad_directions) {
                const OutputState layer =
                    outputs_for(modes[name], up_b | held(BTN_LT3, direction.c_stick));
                CHECK_EQ(layer.leftStickX, plain.leftStickX);
                CHECK_EQ(layer.leftStickY, plain.leftStickY);

                const OutputState without_layer =
                    outputs_for(modes[name], up_b | held(direction.c_stick));
                angles_that_c_stick_changes += without_layer.leftStickX != plain.leftStickX ||
                                               without_layer.leftStickY != plain.leftStickY;
            }
        }
        // Otherwise the checks above would prove nothing.
        CHECK(angles_that_c_stick_changes >= 4);
    }
}

TEST(lt3_layer_only_swaps_the_c_stick_for_the_dpad) {
    Modes modes;
    Random random(6);
    for (const char *name : modes_with_new_dpad) {
        std::vector<uint64_t> with_layer, without_c_stick;
        for (int i = 0; i < 100000; i++) {
            with_layer.push_back(random.Buttons() | held(BTN_LT3));
            without_c_stick.push_back(with_layer.back() & ~c_stick_buttons & ~held(BTN_LT3));
        }
        const std::vector<OutputState> layers = outputs_for_all(modes[name], with_layer);
        const std::vector<OutputState> rests = outputs_for_all(modes[name], without_c_stick);

        for (size_t i = 0; i < with_layer.size(); i++) {
            const OutputState &layer = layers[i], &rest = rests[i];
            uint32_t dpad = 0;
            for (const auto &direction : dpad_directions)
                dpad |= with_layer[i] & held(direction.c_stick) ? direction.dpad : 0;
            CHECK_EQ(layer.buttons, rest.buttons | dpad);
            CHECK_EQ(axes(layer), axes(rest));
            CHECK_EQ(layer.rightStickX, 128);
            CHECK_EQ(layer.rightStickY, 128);
        }
    }
}

TEST(mb4_to_mb7_change_nothing_but_the_dpad) {
    Modes modes;
    Random random(7);
    for (const char *name : modes_with_new_dpad) {
        const uint64_t menu_buttons = held(BTN_MB4, BTN_MB5, BTN_MB6, BTN_MB7);
        std::vector<uint64_t> with_menu, without_menu;
        for (int i = 0; i < 100000; i++) {
            with_menu.push_back(random.Buttons());
            without_menu.push_back(with_menu.back() & ~menu_buttons);
        }
        const std::vector<OutputState> with = outputs_for_all(modes[name], with_menu);
        const std::vector<OutputState> without = outputs_for_all(modes[name], without_menu);

        for (size_t i = 0; i < with_menu.size(); i++) {
            uint32_t dpad = 0;
            for (const auto &direction : dpad_directions)
                dpad |= with_menu[i] & held(direction.menu) ? direction.dpad : 0;
            CHECK_EQ(with[i].buttons, without[i].buttons | dpad);
            CHECK_EQ(axes(with[i]), axes(without[i]));
        }
    }
}

TEST(the_layer_follows_logical_buttons) {
    // Physical LF4 does the job of logical LT3, and the physical LT3 switch is off.
    Modes modes;
    for (GameModeConfig &config : modes.configs) {
        config.button_remapping_count = 2;
        config.button_remapping[0] = { BTN_LF4, BTN_LT3 };
        config.button_remapping[1] = { BTN_LT3, BTN_UNSPECIFIED };
    }
    for (const char *name : modes_with_new_dpad) {
        ControllerMode &mode = modes[name];
        mode.InputMode::SetConfig(*mode.GetConfig());
        CHECK_EQ(
            outputs_for(mode, held(BTN_LF4, BTN_RT4)).buttons,
            output_bit(GP_DPAD_UP)
        );
        const OutputState outputs = outputs_for(mode, held(BTN_LT3, BTN_RT4));
        CHECK_EQ(outputs.buttons, 0u);
        CHECK(outputs.rightStickY > 128);
    }
}

TEST(new_buttons_do_nothing_in_fgc_mode) {
    Modes modes;
    Random random(8);
    for (int i = 0; i < 50000; i++) {
        const uint64_t buttons = random.Buttons();
        const OutputState with = outputs_for(modes["FGC"], buttons);
        const OutputState without = outputs_for(modes["FGC"], buttons & ~new_dpad_buttons);
        CHECK_EQ(with.buttons, without.buttons);
        CHECK_EQ(axes(with), axes(without));
    }
}
