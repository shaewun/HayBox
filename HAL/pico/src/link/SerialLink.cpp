#include "link/SerialLink.hpp"

#include "comms/RemapperDrive.hpp"

#include "link/commands.hpp"
#include "reboot.hpp"

#include <pb_encode.h>
#include <stdio.h>
#include <string.h>

static void put_little_endian(uint8_t *out, uint64_t value, size_t length) {
    for (size_t i = 0; i < length; i++) {
        out[i] = value >> (8 * i);
    }
}

SerialLink::SerialLink(LinkPort &port, ConfigManager &config_manager)
    : _port(port),
      _config_manager(config_manager),
      _decoder(_packet, sizeof(_packet)) {}

void SerialLink::Poll() {
    // The request and the reply share a buffer, so nothing is received until the reply is out.
    if (!_replying) {
        Receive();
    }
    if (_replying) {
        ContinueReply();
    }
}

bool SerialLink::PortIsFree() {
    if (_host_is_active && _port.Millis() - _last_valid_packet_ms >= viewer_pause_ms) {
        _host_is_active = false;
    }
    return !_host_is_active && !_replying;
}

void SerialLink::NoteOtherOutput() {
    _separator_needed = true;
}

void SerialLink::Receive() {
    if (_received_position == _received_length) {
        _received_position = 0;
        _received_length = _port.Read(_received, sizeof(_received));
        if (_received_length == 0) {
            if (_decoder.InPacket() && _port.Millis() - _last_receive_ms >= stall_timeout_ms) {
                _decoder.Reset();
            }
            return;
        }
        _last_receive_ms = _port.Millis();
    }

    while (_received_position < _received_length) {
        switch (_decoder.Push(_received[_received_position++])) {
            case cobs::Decoder::Event::NONE:
                break;
            case cobs::Decoder::Event::MALFORMED:
                // Not a request, so the host is not waiting for a reply.
                break;
            case cobs::Decoder::Event::TOO_LONG:
                _host_is_active = true;
                _last_valid_packet_ms = _port.Millis();
                ReplyError("Packet is too long");
                return;
            case cobs::Decoder::Event::PACKET:
                _host_is_active = true;
                _last_valid_packet_ms = _port.Millis();
                HandlePacket(_decoder.Length());
                return;
        }
    }
}

void SerialLink::ContinueReply() {
    const uint32_t now = _port.Millis();
    size_t room = _port.Writable();
    if (room == 0) {
        if (now - _last_send_ms >= stall_timeout_ms) {
            // The host is gone. End the cut off packet, so that it cannot spoil the next reply.
            _replying = false;
            _separator_needed = true;
        }
        return;
    }
    if (room > max_bytes_per_poll) {
        room = max_bytes_per_poll;
    }

    uint8_t chunk[max_bytes_per_poll];
    size_t length = 0;
    if (_separator_needed) {
        chunk[length++] = 0;
        _separator_needed = false;
    }
    length += _encoder.Read(chunk + length, room - length);
    _port.Write(chunk, length);
    _last_send_ms = now;
    _replying = !_encoder.Done();
}

void SerialLink::Reply(uint8_t command, const uint8_t *payload, size_t payload_length) {
    _encoder.Start(command, payload, payload_length);
    _replying = true;
    _last_send_ms = _port.Millis();
}

void SerialLink::ReplySuccess() {
    Reply(CMD_SUCCESS, nullptr, 0);
}

void SerialLink::ReplyError(const char *text) {
    const size_t length = strnlen(text, ConfigManager::max_error_length);
    memcpy(_packet, text, length);
    Reply(CMD_ERROR, _packet, length);
}

void SerialLink::ReplyResult(bool success, const char *error) {
    if (success) {
        ReplySuccess();
    } else {
        ReplyError(error);
    }
}

void SerialLink::HandlePacket(size_t length) {
    const uint8_t command = _packet[0];
    const uint8_t *payload = &_packet[1];
    const size_t payload_length = length - 1;
    char error[ConfigManager::max_error_length] = "";

    switch (command) {
        case CMD_GET_DEVICE_INFO:
            HandleGetDeviceInfo();
            break;
        case CMD_GET_CONFIG:
            HandleGetConfig();
            break;
        case CMD_SET_CONFIG:
            ReplyResult(_config_manager.Save(payload, payload_length, error), error);
            break;
        case CMD_REBOOT_FIRMWARE:
            reboot_firmware();
            break;
        case CMD_REBOOT_BOOTLOADER:
            reboot_bootloader();
            break;
        case LINK_CMD_GET_LINK_INFO:
            HandleGetLinkInfo();
            break;
        case LINK_CMD_GET_INPUTS:
            HandleGetInputs();
            break;
        case LINK_CMD_PREVIEW_CONFIG:
            ReplyResult(_config_manager.Preview(payload, payload_length, error), error);
            break;
        case LINK_CMD_REVERT_CONFIG:
            ReplyResult(_config_manager.Revert(error), error);
            break;
        case LINK_CMD_ACTIVATE_PROFILE:
            if (payload_length != 1) {
                ReplyError("ACTIVATE_PROFILE needs one byte, the profile number");
            } else {
                ReplyResult(_config_manager.ActivateProfile(payload[0], error), error);
            }
            break;
        case LINK_CMD_GET_DEFAULT_CONFIG: {
            const EncodedConfig config = _config_manager.DefaultConfig();
            Reply(LINK_CMD_DEFAULT_CONFIG, config.data, config.length);
            break;
        }
        default:
            snprintf(error, sizeof(error), "Unknown command ID: %d", command);
            ReplyError(error);
            break;
    }
}

void SerialLink::HandleGetDeviceInfo() {
    static const DeviceInfo device_info = {
        FIRMWARE_NAME,
        FIRMWARE_VERSION,
        DEVICE_NAME,
    };

    pb_ostream_t ostream = pb_ostream_from_buffer(_packet, sizeof(_packet));
    if (!pb_encode(&ostream, DeviceInfo_fields, &device_info)) {
        ReplyError("Failed to encode device info");
        return;
    }
    Reply(CMD_SET_DEVICE_INFO, _packet, ostream.bytes_written);
}

void SerialLink::HandleGetConfig() {
    const EncodedConfig config = _config_manager.SavedConfig();
    if (config.length == 0) {
        ReplyError("Config file is invalid");
        return;
    }
    Reply(CMD_SET_CONFIG, config.data, config.length);
}

void SerialLink::HandleGetLinkInfo() {
    uint8_t *payload = _packet;
    payload[0] = link_version;
    payload[1] = (_config_manager.PreviewIsRunning() ? link_flag_preview_running : 0) |
                 (_config_manager.SavedConfigIsValid() ? link_flag_saved_config_valid : 0) |
                 (remapper_drive::offered ? link_flag_remapper_drive : 0);
    payload[2] = _config_manager.ActiveBackend();
    payload[3] = _config_manager.ActiveProfile();
    put_little_endian(&payload[4], ConfigManager::max_encoded_size, 2);
    Reply(LINK_CMD_LINK_INFO, payload, link_info_payload_length);
}

void SerialLink::HandleGetInputs() {
    const InputSnapshot snapshot = _config_manager.Inputs();
    uint8_t *payload = _packet;
    put_little_endian(&payload[0], snapshot.physical_buttons, 8);
    put_little_endian(&payload[8], snapshot.logical_buttons, 8);
    put_little_endian(&payload[16], snapshot.outputs.buttons, 4);
    memcpy(&payload[20], snapshot.outputs.analog_axes, 6);
    payload[26] = snapshot.profile;
    payload[27] = _inputs_counter++;
    Reply(LINK_CMD_INPUTS, payload, inputs_payload_length);
}
