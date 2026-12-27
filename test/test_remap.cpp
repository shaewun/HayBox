#include "core/remap.hpp"
#include "support/check.hpp"
#include "support/configs.hpp"
#include "support/random.hpp"

static uint64_t remap(const std::vector<ButtonRemap> &remaps, uint64_t physical_buttons) {
    RemapTable table;
    table.Build(remaps.data(), remaps.size());
    const uint64_t logical_buttons = table.Apply(physical_buttons);
    CHECK_EQ(logical_buttons, remap_by_list(physical_buttons, remaps.data(), remaps.size()));
    return logical_buttons;
}

TEST(protocol_vectors_for_button_remap) {
    const ButtonRemap rf1_to_rt1 = { BTN_RF1, BTN_RT1 };
    CHECK_EQ(encode(ButtonRemap_fields, &rf1_to_rt1), (Bytes{ 0x08, 0x11, 0x10, 0x29 }));
    const ButtonRemap lt3_off = { BTN_LT3, BTN_UNSPECIFIED };
    CHECK_EQ(encode(ButtonRemap_fields, &lt3_off), (Bytes{ 0x08, 0x23 }));

    // And the other way around, into what the remapping code uses.
    const Bytes encoded[] = { { 0x08, 0x11, 0x10, 0x29 }, { 0x08, 0x23 } };
    std::vector<ButtonRemap> remaps;
    for (const Bytes &bytes : encoded) {
        ButtonRemap remap = ButtonRemap_init_zero;
        pb_istream_t stream = pb_istream_from_buffer(bytes.data(), bytes.size());
        CHECK(pb_decode(&stream, ButtonRemap_fields, &remap));
        remaps.push_back(remap);
    }
    CHECK_EQ(remap(remaps, held(BTN_RF1, BTN_LT3, BTN_LF1)), held(BTN_RT1, BTN_LF1));
}

TEST(no_entries_changes_nothing) {
    CHECK_EQ(remap({}, ~0ULL), ~0ULL);
    CHECK_EQ(RemapTable().Apply(~0ULL), ~0ULL);
}

TEST(first_entry_for_a_physical_button_wins) {
    const std::vector<ButtonRemap> remaps = {
        { BTN_RF1, BTN_RT1 },
        { BTN_RF1, BTN_RT2 },
        { BTN_RF1, BTN_UNSPECIFIED },
    };
    CHECK_EQ(remap(remaps, held(BTN_RF1)), held(BTN_RT1));
}

TEST(several_physical_buttons_can_drive_one_logical_button) {
    const std::vector<ButtonRemap> remaps = { { BTN_RF1, BTN_RT1 }, { BTN_RF2, BTN_RT1 } };
    CHECK_EQ(remap(remaps, held(BTN_RF1)), held(BTN_RT1));
    CHECK_EQ(remap(remaps, held(BTN_RF2)), held(BTN_RT1));
    CHECK_EQ(remap(remaps, held(BTN_RF1, BTN_RF2)), held(BTN_RT1));
    // RT1 itself has no entry, so it still drives its own slot.
    CHECK_EQ(remap(remaps, held(BTN_RT1)), held(BTN_RT1));
    CHECK_EQ(remap(remaps, 0), 0u);
}

TEST(swapping_two_buttons_does_not_chain) {
    const std::vector<ButtonRemap> remaps = { { BTN_LF1, BTN_MB12 }, { BTN_MB12, BTN_LF1 } };
    CHECK_EQ(remap(remaps, held(BTN_LF1)), held(BTN_MB12));
    CHECK_EQ(remap(remaps, held(BTN_MB12)), held(BTN_LF1));
}

TEST(target_zero_turns_a_button_off) {
    CHECK_EQ(remap({ { BTN_LT3, BTN_UNSPECIFIED } }, held(BTN_LT3, BTN_LT1)), held(BTN_LT1));
}

TEST(entry_without_a_physical_button_does_nothing) {
    CHECK_EQ(remap({ { BTN_UNSPECIFIED, BTN_RT1 } }, held(BTN_LT1)), held(BTN_LT1));
}

TEST(rebuilding_forgets_the_old_table) {
    RemapTable table;
    const ButtonRemap first = { BTN_LF1, BTN_RT1 }, second = { BTN_LF2, BTN_RT2 };
    table.Build(&first, 1);
    table.Build(&second, 1);
    CHECK_EQ(table.Apply(held(BTN_LF1, BTN_LF2)), held(BTN_LF1, BTN_RT2));
    table.Build(nullptr, 0);
    CHECK_EQ(table.Apply(~0ULL), ~0ULL);
}

TEST(table_and_list_agree_on_random_configs) {
    Random random(4);
    for (int config = 0; config < 20000; config++) {
        // Few different buttons gives many duplicates and many-to-one entries. All 60 gives spread.
        const uint32_t buttons = (const uint32_t[]){ 4, 21, _Button_MAX }[random.Below(3)];
        std::vector<ButtonRemap> remaps(random.Below(61));
        for (ButtonRemap &entry : remaps)
            entry = { (Button)random.Below(buttons + 1), (Button)random.Below(buttons + 1) };

        RemapTable table;
        table.Build(remaps.data(), remaps.size());
        for (int i = 0; i < 50; i++) {
            const uint64_t physical = i == 0 ? ~0ULL : random.Buttons();
            CHECK_EQ(
                table.Apply(physical),
                remap_by_list(physical, remaps.data(), remaps.size())
            );
        }
    }
}
