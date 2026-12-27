#ifndef _LINK_SERIALLINK_HPP
#define _LINK_SERIALLINK_HPP

#include "core/ConfigManager.hpp"
#include "link/LinkPort.hpp"
#include "link/cobs.hpp"

/**
 * @brief The device side of docs/PROTOCOL.md. Shared by configurator mode and normal USB play.
 *
 * Poll() never waits, and handles at most max_bytes_per_poll bytes in each direction, so it can run
 * between controller reports. A reply that does not fit in one call is continued in the next ones.
 */
class SerialLink {
  public:
    static constexpr size_t max_bytes_per_poll = 64;
    // How long the input viewer stays quiet after a valid packet.
    static constexpr uint32_t viewer_pause_ms = 2000;
    // Give up on a half received packet, or a reply that the host is not reading, after this long.
    static constexpr uint32_t stall_timeout_ms = 1000;

    SerialLink(LinkPort &port, ConfigManager &config_manager);

    void Poll();

    /** @brief Whether something else, meaning the input viewer, may write to the port now */
    bool PortIsFree();
    /** @brief Tell the link that something else may have written to the port */
    void NoteOtherOutput();

  private:
    void Receive();
    void ContinueReply();
    void HandlePacket(size_t length);

    void Reply(uint8_t command, const uint8_t *payload, size_t payload_length);
    void ReplySuccess();
    void ReplyError(const char *text);
    void ReplyResult(bool success, const char *error);

    void HandleGetDeviceInfo();
    void HandleGetConfig();
    void HandleGetLinkInfo();
    void HandleGetInputs();

    LinkPort &_port;
    ConfigManager &_config_manager;

    // Bytes taken from the port that were not decoded yet, because a packet ended before them.
    uint8_t _received[max_bytes_per_poll];
    size_t _received_length = 0;
    size_t _received_position = 0;
    uint32_t _last_receive_ms = 0;

    // Holds the request, and after that the reply.
    uint8_t _packet[1 + ConfigManager::max_encoded_size];
    cobs::Decoder _decoder;

    cobs::Encoder _encoder;
    bool _replying = false;
    bool _separator_needed = false;
    uint32_t _last_send_ms = 0;

    bool _host_is_active = false;
    uint32_t _last_valid_packet_ms = 0;
    uint8_t _inputs_counter = 0;
};

#endif
