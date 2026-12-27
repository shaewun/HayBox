#ifndef _LINK_COBS_HPP
#define _LINK_COBS_HPP

#include "stdlib.hpp"

/*
 * COBS framing that can stop after any byte and carry on later, so that a long packet can be spread
 * over many loops. The PacketIO library cannot do this: it waits for the rest of the packet.
 *
 * Puts the same bytes on the wire as PacketIO, which stock HayBox uses.
 */
namespace cobs {
    class Decoder {
      public:
        enum class Event {
            NONE, // Nothing complete yet, or an empty packet, which is only a separator.
            PACKET, // A whole packet is in the buffer.
            TOO_LONG, // A well-formed packet ended, but it did not fit in the buffer.
            MALFORMED, // The packet ended in the wrong place. It was probably cut off.
        };

        Decoder(uint8_t *buffer, size_t capacity);

        Event Push(uint8_t wire_byte);
        void Reset();

        /** @brief Length of the packet, valid when Push() returns PACKET, until the next Push() */
        size_t Length() const;
        /** @brief Whether part of a packet has arrived */
        bool InPacket() const;

      private:
        void Append(uint8_t byte);

        uint8_t *_buffer;
        size_t _capacity;
        size_t _length = 0;
        uint8_t _block_remaining = 0;
        bool _zero_before_next_block = false;
        bool _in_packet = false;
        bool _packet_ended = false;
    };

    class Encoder {
      public:
        /**
         * @brief Start a packet that consists of a command byte and a payload.
         *
         * @param payload Has to stay unchanged until Done()
         */
        void Start(uint8_t command, const uint8_t *payload, size_t payload_length);

        /**
         * @brief Get the next bytes to put on the wire.
         *
         * @return The number of bytes written to out. Less than max only when the packet ended
         */
        size_t Read(uint8_t *out, size_t max);
        bool Done() const;

      private:
        enum class State { BLOCK_START, BLOCK_DATA, END, DONE };

        uint8_t ByteAt(size_t index) const;

        State _state = State::DONE;
        uint8_t _command = 0;
        const uint8_t *_payload = nullptr;
        size_t _length = 0; // Including the command byte.
        size_t _position = 0;
        uint8_t _block_remaining = 0;
        bool _block_is_full = false;
    };
}

#endif
