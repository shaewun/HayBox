#include "link/cobs.hpp"
#include "support/check.hpp"
#include "support/host.hpp"
#include "support/random.hpp"

// PacketIO declares its own millis() when it is not built for Arduino.
#define millis packetio_millis
#include <cobs/Print.h>
#undef millis

using Event = cobs::Decoder::Event;

// The library that stock HayBox frames its packets with.
static Bytes frame_with_packetio(const Bytes &packet) {
    struct : Print {
        Bytes bytes;
        size_t write(uint8_t byte) override {
            bytes.push_back(byte);
            return 1;
        }
        size_t write(const uint8_t *buffer, size_t size) override {
            bytes.insert(bytes.end(), buffer, buffer + size);
            return size;
        }
    } wire;
    packetio::COBSPrint out(wire);
    for (uint8_t byte : packet)
        out.write(byte);
    out.end();
    return wire.bytes;
}

static Bytes frame_with_firmware(const Bytes &packet, size_t chunk_size) {
    cobs::Encoder encoder;
    encoder.Start(packet[0], packet.data() + 1, packet.size() - 1);
    Bytes wire;
    while (!encoder.Done()) {
        uint8_t chunk[300];
        const size_t length = encoder.Read(chunk, chunk_size);
        CHECK(length <= chunk_size);
        CHECK(length > 0);
        wire.insert(wire.end(), chunk, chunk + length);
        if (length == 0)
            break;
    }
    return wire;
}

static Bytes random_packet(Random &random, size_t length) {
    // Without zeros, with some, and with many.
    const uint32_t one_in = (const uint32_t[]){ 0, 300, 3 }[random.Below(3)];
    Bytes packet(length);
    for (uint8_t &byte : packet)
        byte = one_in != 0 && random.Below(one_in) == 0 ? 0 : 1 + random.Below(255);
    return packet;
}

TEST(protocol_vectors) {
    const struct {
        Bytes decoded, wire;
    } vectors[] = {
        { { 0x01 }, { 0x02, 0x01, 0x00 } },
        { { 0x40 }, { 0x02, 0x40, 0x00 } },
        { { 0x41, 1, 2, 2, 1, 0x00, 0x40 }, { 0x06, 0x41, 1, 2, 2, 1, 0x02, 0x40, 0x00 } },
        { { 0x46, 0x03 }, { 0x03, 0x46, 0x03, 0x00 } },
    };
    for (const auto &vector : vectors) {
        CHECK_EQ(frame_with_firmware(vector.decoded, 64), vector.wire);
        CHECK_EQ(frame(vector.decoded), vector.wire);

        uint8_t buffer[16];
        cobs::Decoder decoder(buffer, sizeof(buffer));
        for (size_t i = 0; i < vector.wire.size(); i++) {
            const bool last = i == vector.wire.size() - 1;
            CHECK(decoder.Push(vector.wire[i]) == (last ? Event::PACKET : Event::NONE));
        }
        CHECK_EQ(Bytes(buffer, buffer + decoder.Length()), vector.decoded);
    }
}

TEST(same_wire_bytes_as_packetio_and_decodes_back) {
    Random random(1);
    std::vector<uint8_t> buffer(2000);
    cobs::Decoder decoder(buffer.data(), buffer.size());
    for (size_t i = 0; i < 6000; i++) {
        // Every length up to 1200, which covers the special cases around 254 bytes several times.
        const Bytes packet = random_packet(random, 1 + i % 1200);
        const Bytes wire = frame_with_firmware(packet, 1 + random.Below(64));
        CHECK_EQ(wire, frame_with_packetio(packet));
        CHECK(std::count(wire.begin(), wire.end(), 0) == 1);

        // The host may leave out the empty last block that PacketIO adds after 254 bytes.
        for (const Bytes &sent : { wire, frame(packet) }) {
            Event event = Event::NONE;
            for (uint8_t byte : sent)
                event = decoder.Push(byte);
            CHECK(event == Event::PACKET);
            CHECK(Bytes(buffer.data(), buffer.data() + decoder.Length()) == packet);
            CHECK(!decoder.InPacket());
        }
        CHECK(unframe(Bytes(wire.begin(), wire.end() - 1)) == packet);
    }
}

TEST(lone_zeros_are_not_packets) {
    uint8_t buffer[4];
    cobs::Decoder decoder(buffer, sizeof(buffer));
    for (int i = 0; i < 5; i++)
        CHECK(decoder.Push(0) == Event::NONE);
}

TEST(cut_off_packet_is_malformed_and_the_next_one_is_fine) {
    uint8_t buffer[8];
    cobs::Decoder decoder(buffer, sizeof(buffer));
    CHECK(decoder.Push(0x05) == Event::NONE);
    CHECK(decoder.Push(0x46) == Event::NONE);
    CHECK(decoder.InPacket());
    CHECK(decoder.Push(0x00) == Event::MALFORMED);
    CHECK(decoder.Push(0x02) == Event::NONE);
    CHECK(decoder.Push(0x40) == Event::NONE);
    CHECK(decoder.Push(0x00) == Event::PACKET);
    CHECK_EQ(decoder.Length(), 1u);
    CHECK_EQ(buffer[0], 0x40);
}

TEST(packet_that_fits_exactly_and_one_byte_more) {
    Random random(2);
    for (size_t capacity : { 1, 7, 254, 255, 600 }) {
        // One guard byte, which has to survive.
        Bytes buffer(capacity + 1, 0xAA);
        cobs::Decoder decoder(buffer.data(), capacity);
        const struct {
            size_t length;
            Event event;
        } cases[] = {
            { capacity, Event::PACKET },
            { capacity + 1, Event::TOO_LONG },
            { capacity * 3, Event::TOO_LONG },
            { capacity, Event::PACKET },
        };
        for (const auto &c : cases) {
            Event event = Event::NONE;
            for (uint8_t byte : frame(random_packet(random, c.length)))
                event = decoder.Push(byte);
            CHECK(event == c.event);
            CHECK_EQ(buffer[capacity], 0xAA);
        }
    }
}

TEST(any_bytes_at_all_are_safe) {
    // The address sanitizer catches writes outside the buffer.
    Random random(3);
    Bytes buffer(50);
    cobs::Decoder decoder(buffer.data(), buffer.size());
    for (int i = 0; i < 500000; i++) {
        if (decoder.Push(random.Below(8) == 0 ? 0 : random.Next()) == Event::PACKET)
            CHECK(decoder.Length() >= 1 && decoder.Length() <= buffer.size());
    }
}
