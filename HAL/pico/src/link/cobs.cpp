#include "link/cobs.hpp"

// A block with this length byte holds the maximum of 254 bytes, and does not stand for a zero.
static constexpr uint8_t full_block = 0xFF;
static constexpr uint8_t max_block_data = full_block - 1;

cobs::Decoder::Decoder(uint8_t *buffer, size_t capacity) : _buffer(buffer), _capacity(capacity) {}

void cobs::Decoder::Reset() {
    _length = 0;
    _block_remaining = 0;
    _zero_before_next_block = false;
    _in_packet = false;
    _packet_ended = false;
}

size_t cobs::Decoder::Length() const {
    return _length;
}

bool cobs::Decoder::InPacket() const {
    return _in_packet;
}

void cobs::Decoder::Append(uint8_t byte) {
    if (_length < _capacity) {
        _buffer[_length] = byte;
    }
    // Keep counting past the end, to tell a packet that is too long from one that just fits.
    _length++;
}

cobs::Decoder::Event cobs::Decoder::Push(uint8_t wire_byte) {
    if (_packet_ended) {
        Reset();
    }

    if (wire_byte == 0) {
        const bool cut_off = _block_remaining != 0;
        const bool empty = _length == 0;
        _in_packet = false;
        _packet_ended = true;
        if (cut_off) {
            return Event::MALFORMED;
        }
        if (empty) {
            return Event::NONE;
        }
        return _length > _capacity ? Event::TOO_LONG : Event::PACKET;
    }

    _in_packet = true;
    if (_block_remaining > 0) {
        Append(wire_byte);
        _block_remaining--;
        return Event::NONE;
    }

    // This byte is the length of a new block. Blocks are separated by the zeros that were taken out.
    if (_zero_before_next_block) {
        Append(0);
    }
    _block_remaining = wire_byte - 1;
    _zero_before_next_block = wire_byte != full_block;
    return Event::NONE;
}

void cobs::Encoder::Start(uint8_t command, const uint8_t *payload, size_t payload_length) {
    _state = State::BLOCK_START;
    _command = command;
    _payload = payload;
    _length = payload_length + 1;
    _position = 0;
}

bool cobs::Encoder::Done() const {
    return _state == State::DONE;
}

uint8_t cobs::Encoder::ByteAt(size_t index) const {
    return index == 0 ? _command : _payload[index - 1];
}

size_t cobs::Encoder::Read(uint8_t *out, size_t max) {
    size_t written = 0;
    while (written < max && _state != State::DONE) {
        switch (_state) {
            case State::BLOCK_START: {
                uint8_t data_length = 0;
                while (data_length < max_block_data && _position + data_length < _length &&
                       ByteAt(_position + data_length) != 0) {
                    data_length++;
                }
                _block_remaining = data_length;
                _block_is_full = data_length == max_block_data;
                out[written++] = data_length + 1;
                break;
            }
            case State::BLOCK_DATA:
                out[written++] = ByteAt(_position++);
                _block_remaining--;
                break;
            case State::END:
                out[written++] = 0;
                _state = State::DONE;
                continue;
            case State::DONE:
                break;
        }

        if (_block_remaining > 0) {
            _state = State::BLOCK_DATA;
        } else if (_block_is_full) {
            // Like PacketIO, start another block even if there is no data left for it.
            _state = State::BLOCK_START;
        } else if (_position < _length) {
            // The block stopped at a zero, which the next block stands for.
            _position++;
            _state = State::BLOCK_START;
        } else {
            _state = State::END;
        }
    }
    return written;
}
