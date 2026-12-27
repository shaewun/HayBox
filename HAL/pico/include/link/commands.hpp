#ifndef _LINK_COMMANDS_HPP
#define _LINK_COMMANDS_HPP

#include <config.pb.h>

/*
 * The protocol is in docs/PROTOCOL.md. Commands 1-8 come from stock HayBox and are in the
 * Command enum of config.proto.
 */

enum LinkCommand : uint8_t {
    LINK_CMD_GET_LINK_INFO = 0x40,
    LINK_CMD_LINK_INFO = 0x41,
    LINK_CMD_GET_INPUTS = 0x42,
    LINK_CMD_INPUTS = 0x43,
    LINK_CMD_PREVIEW_CONFIG = 0x44,
    LINK_CMD_REVERT_CONFIG = 0x45,
    LINK_CMD_ACTIVATE_PROFILE = 0x46,
    LINK_CMD_GET_DEFAULT_CONFIG = 0x47,
    LINK_CMD_DEFAULT_CONFIG = 0x48,
};

constexpr uint8_t link_version = 1;

constexpr uint8_t link_flag_preview_running = 1 << 0;
constexpr uint8_t link_flag_saved_config_valid = 1 << 1;
constexpr uint8_t link_flag_remapper_drive = 1 << 2;

constexpr size_t link_info_payload_length = 6;
constexpr size_t inputs_payload_length = 28;

#endif
