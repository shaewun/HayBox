#ifndef _UTIL_CONFIG_CODEC_HPP
#define _UTIL_CONFIG_CODEC_HPP

#include "stdlib.hpp"

#include <config.pb.h>

/**
 * @brief Something to call every so often during longer work, so that controller reports keep going
 * out on time.
 */
struct KeepAlive {
    void (*callback)(void *context) = nullptr;
    void *context = nullptr;

    void operator()() const {
        if (callback != nullptr) {
            callback(context);
        }
    }
};

/**
 * @brief Decode a Config and check that it is safe to run. Used for the config in flash as well as
 * those from the host.
 *
 * @param config Is overwritten even if this fails, so never pass the running config
 * @param error Set to a message for the user if this fails
 * @return true if the config is valid
 */
bool decode_config(
    const uint8_t *encoded,
    size_t encoded_length,
    Config &config,
    char *error,
    size_t error_size,
    KeepAlive keep_alive = {}
);

/**
 * @brief An extra check for configs from the host, for references to entries that do not exist.
 *
 * The firmware can run with these, so they are no reason to throw away a config that is already in
 * flash. But they are always a mistake, so do not accept new ones.
 */
bool check_references(const Config &config, char *error, size_t error_size);

#endif
