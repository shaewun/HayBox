#pragma once

#include <Arduino.h>
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

typedef std::vector<uint8_t> Bytes;

/*
 * The host side of the framing, written straight from the definition of COBS rather than shared with
 * the firmware, so that a mistake there cannot hide itself.
 */

/** @brief One packet as it goes on the wire, including the 0x00 at the end */
inline Bytes frame(const Bytes &packet) {
    Bytes wire;
    size_t position = 0;
    while (true) {
        size_t end = position;
        while (end < packet.size() && end - position < 254 && packet[end] != 0)
            end++;
        wire.push_back(end - position + 1);
        wire.insert(wire.end(), packet.begin() + position, packet.begin() + end);
        if (end == packet.size())
            break;
        position = end - position == 254 ? end : end + 1;
    }
    wire.push_back(0);
    return wire;
}

/** @brief Decode one chunk from the wire, without its 0x00. Nothing if it is not a packet */
inline std::optional<Bytes> unframe(const Bytes &chunk) {
    Bytes packet;
    size_t position = 0;
    while (position < chunk.size()) {
        const uint8_t code = chunk[position++];
        if (position + code - 1 > chunk.size())
            return std::nullopt;
        packet.insert(packet.end(), chunk.begin() + position, chunk.begin() + position + code - 1);
        position += code - 1;
        if (code != 0xFF && position < chunk.size())
            packet.push_back(0);
    }
    return packet.empty() ? std::nullopt : std::optional<Bytes>(packet);
}

/** @brief Split what arrived at the zeros, and drop what is not a packet, as the page does */
inline std::vector<Bytes> packets_in(const Bytes &wire) {
    std::vector<Bytes> packets;
    auto start = wire.begin();
    for (auto end = std::find(start, wire.end(), 0); end != wire.end();
         end = std::find(start, wire.end(), 0)) {
        if (std::optional<Bytes> packet = unframe(Bytes(start, end)))
            packets.push_back(*packet);
        start = end + 1;
    }
    return packets;
}

inline Bytes operator+(const Bytes &a, const Bytes &b) {
    Bytes joined = a;
    joined.insert(joined.end(), b.begin(), b.end());
    return joined;
}

inline std::string text_of(const Bytes &packet) {
    return std::string(packet.begin() + 1, packet.end());
}
