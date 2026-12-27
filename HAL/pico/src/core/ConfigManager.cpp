#include "core/ConfigManager.hpp"

#include "core/mode_selection.hpp"

#include <new>
#include <pb_encode.h>
#include <stdio.h>
#include <string.h>

ConfigManager::ConfigManager(
    InputState &inputs,
    Config &running_config,
    const Config &default_config,
    ConfigStorage &storage
)
    : _inputs(inputs),
      _running_config(running_config),
      _storage(storage) {
    char error[max_error_length];
    _saved_length = _storage.LoadEncoded(_saved, sizeof(_saved));
    _saved_is_valid = _saved_length > 0 && DecodeToScratch(_saved, _saved_length, error);

    size_t length;
    if (pb_get_encoded_size(&length, Config_fields, &default_config)) {
        _default.reset(new (std::nothrow) uint8_t[length]);
    }
    if (_default) {
        pb_ostream_t ostream = pb_ostream_from_buffer(_default.get(), length);
        _default_length = pb_encode(&ostream, Config_fields, &default_config) ? length : 0;
    }
}

void ConfigManager::AttachBackends(CommunicationBackend **backends, size_t backends_count) {
    _backends = backends;
    _backends_count = backends_count;
}

bool ConfigManager::Preview(
    const uint8_t *encoded,
    size_t length,
    char (&error)[max_error_length]
) {
    if (!DecodeToScratch(encoded, length, error) ||
        !check_references(_scratch_config, error, sizeof(error))) {
        return false;
    }
    ApplyScratch();
    _preview_is_running = true;
    return true;
}

bool ConfigManager::Revert(char (&error)[max_error_length]) {
    if (!_saved_is_valid) {
        snprintf(error, sizeof(error), "There is no valid saved config to go back to");
        return false;
    }
    if (!DecodeToScratch(_saved, _saved_length, error)) {
        return false;
    }
    ApplyScratch();
    _preview_is_running = false;
    return true;
}

bool ConfigManager::Save(const uint8_t *encoded, size_t length, char (&error)[max_error_length]) {
    if (length > sizeof(_saved)) {
        snprintf(error, sizeof(error), "Config is longer than %u bytes", (unsigned)sizeof(_saved));
        return false;
    }
    if (!DecodeToScratch(encoded, length, error) ||
        !check_references(_scratch_config, error, sizeof(error))) {
        return false;
    }
    // Save first and apply after, so that a failed save leaves the running config alone as well.
    if (!_storage.SaveEncoded(encoded, length)) {
        snprintf(error, sizeof(error), "Failed to save config to memory");
        return false;
    }
    memcpy(_saved, encoded, length);
    _saved_length = length;
    _saved_is_valid = true;

    ApplyScratch();
    _preview_is_running = false;
    return true;
}

bool ConfigManager::ActivateProfile(uint8_t profile, char (&error)[max_error_length]) {
    if (_backends_count == 0) {
        snprintf(error, sizeof(error), "No profile can run in configurator mode");
        return false;
    }
    if (profile < 1 || profile > _running_config.game_mode_configs_count) {
        snprintf(
            error,
            sizeof(error),
            "There is no profile %d, only 1 to %d",
            profile,
            _running_config.game_mode_configs_count
        );
        return false;
    }
    if (!activate_profile(_backends, _backends_count, _running_config, profile)) {
        snprintf(error, sizeof(error), "Profile %d cannot run in this USB mode", profile);
        return false;
    }
    return true;
}

EncodedConfig ConfigManager::SavedConfig() const {
    return { _saved, _saved_length };
}

EncodedConfig ConfigManager::DefaultConfig() const {
    return { _default.get(), _default_length };
}

bool ConfigManager::SavedConfigIsValid() const {
    return _saved_is_valid;
}

bool ConfigManager::PreviewIsRunning() const {
    return _preview_is_running;
}

CommunicationBackendId ConfigManager::ActiveBackend() const {
    return _backends_count > 0 ? _backends[0]->BackendId() : COMMS_BACKEND_CONFIGURATOR;
}

uint8_t ConfigManager::ActiveProfile() const {
    return _backends_count > 0 ? active_profile(_backends[0], _running_config) : 0;
}

InputSnapshot ConfigManager::Inputs() const {
    InputSnapshot snapshot;
    snapshot.physical_buttons = _inputs.buttons;
    snapshot.logical_buttons = snapshot.physical_buttons;
    snapshot.outputs = OutputState();
    snapshot.profile = ActiveProfile();
    if (_backends_count > 0) {
        InputMode *mode = _backends[0]->CurrentGameMode();
        if (mode != nullptr) {
            snapshot.logical_buttons = mode->RemapButtons(snapshot.physical_buttons);
        }
        snapshot.outputs = _backends[0]->GetOutputs();
    }
    return snapshot;
}

bool ConfigManager::DecodeToScratch(
    const uint8_t *encoded,
    size_t length,
    char (&error)[max_error_length]
) {
    const KeepAlive keep_alive = {
        [](void *manager) { static_cast<ConfigManager *>(manager)->SendDueReport(); },
        this,
    };
    return decode_config(encoded, length, _scratch_config, error, sizeof(error), keep_alive);
}

void ConfigManager::ApplyScratch() {
    apply_config(_backends, _backends_count, _running_config, _scratch_config);
    SendDueReport();
}

void ConfigManager::SendDueReport() {
    if (_backends_count == 0 || !_backends[0]->ReadyToSend()) {
        return;
    }
    _backends[0]->SendReport();
    if (current_kb_mode != nullptr) {
        current_kb_mode->SendReport(_inputs);
    }
}
