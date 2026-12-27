#ifndef _INPUT_PCA9671INPUT_HPP
#define _INPUT_PCA9671INPUT_HPP

#include "core/InputSource.hpp"

#include <PCF8575.h>
#include <Wire.h>
#include <config.pb.h>

typedef struct {
    Button button;
    uint8_t bit;
} Pca9671ButtonMapping;

class Pca9671Input : public InputSource {
  public:
    // Safe to construct as a global: no hardware is touched until the first UpdateInputs() call.
    Pca9671Input(
        const Pca9671ButtonMapping *button_mappings,
        size_t button_count,
        TwoWire &wire = Wire,
        int sda_pin = -1,
        int scl_pin = -1,
        uint8_t i2c_addr = 0x20
    );
    InputScanSpeed ScanSpeed();
    void UpdateInputs(InputState &inputs);

  protected:
    const Pca9671ButtonMapping *_button_mappings;
    size_t _button_count;
    PCF8575 _pcf;

  private:
    // The fastest SCL rate the PCA9671 is rated for (Fast-mode Plus).
    static constexpr uint32_t i2c_clock_hz = 1'000'000;
    // A read takes about 30us, so this only triggers if the bus is stuck.
    static constexpr uint32_t i2c_timeout_ms = 2;
    // Consecutive failed reads to ride out before treating every button as released.
    static constexpr uint8_t max_failed_reads = 8;
    // How often to restart the bus while the expander is not answering.
    static constexpr uint32_t recovery_interval_ms = 50;

    TwoWire &_wire;
    int _sda_pin;
    int _scl_pin;
    bool _initialized = false;
    uint8_t _failed_reads = 0;
    uint32_t _last_initialized_ms = 0;

    void Initialize();
    void ReleaseBus();
    virtual void UpdateButtonState(InputState &inputs, size_t button_mapping_index, bool pressed);
};

#endif
