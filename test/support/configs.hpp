#pragma once

#include "config_defaults.hpp"
#include "host.hpp"

#include <config.pb.h>
#include <fstream>
#include <pb_decode.h>
#include <pb_encode.h>
#include <stdexcept>
#include <string>

inline Bytes encode(const pb_msgdesc_t *fields, const void *message) {
    size_t length;
    if (!pb_get_encoded_size(&length, fields, message))
        throw std::runtime_error("cannot encode");
    Bytes encoded(length);
    pb_ostream_t stream = pb_ostream_from_buffer(encoded.data(), encoded.size());
    if (!pb_encode(&stream, fields, message))
        throw std::runtime_error("cannot encode");
    return encoded;
}
inline Bytes encode(const Config &config) {
    return encode(Config_fields, &config);
}

/**
 * @brief The config that Rectangle Corner's firmware (schism-RCFW-1.3.0) saves on a Schism.
 *
 * It is stored as hex, because Git might change the line endings in a binary file without NUL bytes.
 */
inline Bytes rectangle_corner_config() {
    std::ifstream file(FIXTURES "/rectangle_corner_config.hex");
    Bytes encoded;
    for (char digits[2]; file >> digits[0] >> digits[1];)
        encoded.push_back((uint8_t)std::stoi(std::string(digits, 2), nullptr, 16));
    if (encoded.size() != 463)
        throw std::runtime_error("rectangle_corner_config.hex is missing or damaged");
    return encoded;
}

/** @brief The default config, with the first remap of the first profile set, to tell configs apart */
inline Config config_with_remap(Button physical, Button logical) {
    Config config = default_config;
    config.game_mode_configs[0].button_remapping_count = 1;
    config.game_mode_configs[0].button_remapping[0] = { physical, logical };
    return config;
}

/** @brief Whether all bytes that Protobuf stores are the same */
inline bool same_config(const Config &a, const Config &b) {
    return encode(a) == encode(b);
}

constexpr uint64_t bit(Button button) {
    return 1ULL << (button - 1);
}
template <typename... Buttons> constexpr uint64_t held(Buttons... buttons) {
    return (0ULL | ... | bit(buttons));
}
