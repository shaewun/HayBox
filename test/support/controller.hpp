#pragma once

#include "comms/ConfiguratorBackend.hpp"
#include "comms/SerialLinkBackend.hpp"
#include "configs.hpp"
#include "core/KeyboardMode.hpp"
#include "core/Persistence.hpp"
#include "core/mode_selection.hpp"
#include "host.hpp"
#include "link/commands.hpp"

#include <functional>
#include <memory>

namespace fake {
    inline int firmware_reboots = 0;
    inline int bootloader_reboots = 0;

    /** @brief Forget everything that earlier tests did to the fake hardware */
    inline void reset() {
        now_ms = 100000;
        Serial = UsbSerial();
        flash = Flash();
        // The keyboard mode is a global, so it has to be told that it lost power.
        if (current_kb_mode != nullptr)
            current_kb_mode->ReleaseAllKeys();
        keys_held_on_host.clear();
        firmware_reboots = 0;
        bootloader_reboots = 0;
        current_kb_mode = nullptr;
    }
}

/** @brief Stands in for the DInput and XInput backends, which need a USB host */
class FakeUsbBackend : public CommunicationBackend {
  public:
    FakeUsbBackend(InputState &inputs, CommunicationBackendId id)
        : CommunicationBackend(inputs, nullptr, 0),
          _id(id) {}

    CommunicationBackendId BackendId() { return _id; }
    bool ReadyToSend() { return ready; }
    void SendReport() {
        UpdateOutputs();
        reports++;
        if (on_report)
            on_report();
    }

    bool ready = true;
    int reports = 0;
    std::function<void()> on_report;

  private:
    CommunicationBackendId _id;
};

/**
 * @brief A controller that is plugged into a PC, running the real link, config, mode and viewer code
 * with the same main loop as config/schism/config.cpp.
 */
class Controller {
  public:
    /** @param saved_config What is in flash when it is plugged in */
    explicit Controller(
        CommunicationBackendId backend_id = COMMS_BACKEND_XINPUT,
        const Config &saved_config = default_config
    )
        : config(default_config) {
        fake::reset();
        persistence.SaveConfig(const_cast<Config &>(saved_config));
        PlugIn(backend_id);
    }

    void PlugIn(CommunicationBackendId backend_id) {
        persistence.LoadOrCreateConfig(config);
        if (backend_id == COMMS_BACKEND_CONFIGURATOR) {
            _configurator.reset(new ConfiguratorBackend(inputs, nullptr, 0, config, default_config));
            backends = { _configurator.get() };
        } else {
            usb.reset(new FakeUsbBackend(inputs, backend_id));
            _link.reset(new SerialLinkBackend(inputs, nullptr, 0, config, default_config));
            backends = { usb.get(), _link.get() };
            _link->AttachBackends(backends.data(), backends.size());
            set_mode(usb.get(), config.game_mode_configs[0], config);
        }
        setup_mode_activation_bindings(config.game_mode_configs, config.game_mode_configs_count);
        current_mode_index_reset();
    }

    /** @brief One pass of loop(), which takes 1 ms here */
    void Loop() {
        select_mode(backends.data(), backends.size(), config);
        for (CommunicationBackend *backend : backends)
            backend->SendReport();
        if (current_kb_mode != nullptr)
            current_kb_mode->SendReport(backends[0]->GetInputs());
        fake::now_ms++;
    }
    void LoopFor(uint32_t ms) {
        for (uint32_t i = 0; i < ms; i++)
            Loop();
    }

    void Hold(uint64_t buttons) {
        inputs.buttons = buttons;
        Loop();
    }
    OutputState &Outputs() { return backends[0]->GetOutputs(); }

    void SendRaw(const Bytes &wire) {
        Serial.to_device.insert(Serial.to_device.end(), wire.begin(), wire.end());
    }

    /** @return Everything on the wire until 5 ms after the reply, viewer lines included */
    Bytes RawExchange(const Bytes &wire) {
        Serial.to_host.clear();
        SendRaw(wire);
        for (int i = 0; i < 2000 && packets_in(Serial.to_host).empty(); i++)
            Loop();
        LoopFor(5);
        return Serial.to_host;
    }

    /** @return The reply, or an empty packet if there was not exactly one */
    Bytes Request(uint8_t command, const Bytes &payload = {}) {
        const std::vector<Bytes> replies = packets_in(RawExchange(frame(Bytes{ command } + payload)));
        return replies.size() == 1 ? replies[0] : Bytes();
    }

    InputState inputs;
    Config config;
    std::unique_ptr<FakeUsbBackend> usb;
    std::vector<CommunicationBackend *> backends;

  private:
    // The mode selection remembers the last profile for as long as the controller has power.
    static void current_mode_index_reset() {
        extern size_t current_mode_index;
        current_mode_index = SIZE_MAX;
    }

    std::unique_ptr<SerialLinkBackend> _link;
    std::unique_ptr<ConfiguratorBackend> _configurator;
};
