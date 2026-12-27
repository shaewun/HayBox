#ifndef _CORE_CONFIGMANAGER_HPP
#define _CORE_CONFIGMANAGER_HPP

#include "core/CommunicationBackend.hpp"
#include "core/ConfigStorage.hpp"
#include "core/state.hpp"
#include "util/config_codec.hpp"

#include <config.pb.h>
#include <memory>

struct EncodedConfig {
    const uint8_t *data;
    size_t length;
};

struct InputSnapshot {
    uint64_t physical_buttons;
    uint64_t logical_buttons; // After remapping, before SOCD.
    OutputState outputs;
    uint8_t profile; // Starting at 1. 0 means none.
};

/**
 * @brief Changes the config while the controller is running.
 *
 * There are three copies of the config: the running one, the saved one, and a scratch one that new
 * configs are decoded into. Only a config that passed every check moves from scratch to running, so
 * a rejected config changes nothing.
 */
class ConfigManager {
  public:
    // The largest Config that config.proto and config.options allow is just under this.
    static constexpr size_t max_encoded_size = 16384;
    static constexpr size_t max_error_length = 100;

    /**
     * @brief Reads the saved config from storage, so create this before reports start.
     */
    ConfigManager(
        InputState &inputs,
        Config &running_config,
        const Config &default_config,
        ConfigStorage &storage
    );

    /**
     * @brief Set the backends that run a game mode. In configurator mode there are none.
     *
     * The first one is the primary backend. Its reports are kept going during longer work.
     */
    void AttachBackends(CommunicationBackend **backends, size_t backends_count);

    bool Preview(const uint8_t *encoded, size_t length, char (&error)[max_error_length]);
    bool Revert(char (&error)[max_error_length]);
    bool ActivateProfile(uint8_t profile, char (&error)[max_error_length]);
    /**
     * @brief Check, save and apply a config. The only thing here that can hold up reports.
     */
    bool Save(const uint8_t *encoded, size_t length, char (&error)[max_error_length]);

    EncodedConfig SavedConfig() const;
    EncodedConfig DefaultConfig() const;
    bool SavedConfigIsValid() const;
    bool PreviewIsRunning() const;

    CommunicationBackendId ActiveBackend() const;
    uint8_t ActiveProfile() const;
    InputSnapshot Inputs() const;

  private:
    bool DecodeToScratch(const uint8_t *encoded, size_t length, char (&error)[max_error_length]);
    void ApplyScratch();
    void SendDueReport();

    InputState &_inputs;
    Config &_running_config;
    ConfigStorage &_storage;
    CommunicationBackend **_backends = nullptr;
    size_t _backends_count = 0;

    // What is in storage, kept in RAM because reading flash would hold up reports.
    uint8_t _saved[max_encoded_size];
    size_t _saved_length = 0;
    bool _saved_is_valid = false;

    std::unique_ptr<uint8_t[]> _default;
    size_t _default_length = 0;

    Config _scratch_config;
    bool _preview_is_running = false;
};

#endif
