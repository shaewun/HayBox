#include "input/Pca9671Input.hpp"

#include "util/state_util.hpp"

#include <hardware/gpio.h>
#include <pico/time.h>

Pca9671Input::Pca9671Input(
    const Pca9671ButtonMapping *button_mappings,
    size_t button_count,
    TwoWire &wire,
    int sda_pin,
    int scl_pin,
    uint8_t i2c_addr
)
    : _pcf(i2c_addr, &wire),
      _wire(wire) {
    _button_mappings = button_mappings;
    _button_count = button_count;
    _sda_pin = sda_pin;
    _scl_pin = scl_pin;
}

InputScanSpeed Pca9671Input::ScanSpeed() {
    return InputScanSpeed::FAST;
}

void Pca9671Input::Initialize() {
    // This must not happen in the constructor. Global constructors run before main() raises the CPU
    // clock from 125MHz to F_CPU, and the I2C clock divider is only calculated once, in begin(). Any
    // later CPU clock change speeds up the I2C bus by the same ratio.
    _wire.end();
    ReleaseBus();
#ifdef ARDUINO_PICO_REVISION
    if (_sda_pin >= 0 && _scl_pin >= 0) {
        _wire.setSDA(_sda_pin);
        _wire.setSCL(_scl_pin);
    }
    _wire.setTimeout(i2c_timeout_ms, true);
#endif
    _wire.setClock(i2c_clock_hz);
    _wire.begin();
    _pcf.begin();
    _pcf.lastError(); // Clear any error from begin(), so it is not blamed on the first read.

    _last_initialized_ms = to_ms_since_boot(get_absolute_time());
    _initialized = true;
}

void Pca9671Input::ReleaseBus() {
    // If the Pico restarts partway through a read without losing power, the expander can be left holding
    // SDA low, waiting for clocks that never come, and every read then fails. Clock the expander until
    // it lets go, then send a STOP.
    if (_sda_pin < 0 || _scl_pin < 0) {
        return;
    }

    // Open drain: the output value stays low, and a line is released by making it an input.
    auto release = [](uint pin) {
        gpio_set_dir(pin, GPIO_IN);
        busy_wait_us(5);
    };
    auto pull_low = [](uint pin) {
        gpio_set_dir(pin, GPIO_OUT);
        busy_wait_us(5);
    };
    for (uint pin : { (uint)_sda_pin, (uint)_scl_pin }) {
        gpio_init(pin); // Input, output value low.
        gpio_pull_up(pin);
    }
    busy_wait_us(5);

    for (int i = 0; i < 9 && !gpio_get(_sda_pin); i++) {
        pull_low(_scl_pin);
        release(_scl_pin);
    }

    pull_low(_scl_pin);
    pull_low(_sda_pin);
    release(_scl_pin);
    release(_sda_pin);
}

void Pca9671Input::UpdateInputs(InputState &inputs) {
    if (!_initialized) {
        Initialize();
    }

    uint16_t pin_values = _pcf.read16();

    // Inputs are active low, and after a failed read the library returns its last value, which is 0
    // (every button pressed) if no read has ever succeeded. Never use that value.
    if (_pcf.lastError() == PCF8575_OK) {
        _failed_reads = 0;
    } else if (_failed_reads < max_failed_reads) {
        _failed_reads++;
        return; // Leave the buttons as they were.
    } else {
        pin_values = 0xFFFF; // Expander is gone, so release everything rather than leave it stuck.
        if (to_ms_since_boot(get_absolute_time()) - _last_initialized_ms >= recovery_interval_ms) {
            Initialize();
        }
    }

    for (size_t i = 0; i < _button_count; i++) {
        UpdateButtonState(inputs, i, !(pin_values & (1 << _button_mappings[i].bit)));
    }
}

void Pca9671Input::UpdateButtonState(
    InputState &inputs,
    size_t button_mapping_index,
    bool pressed
) {
    set_button(inputs.buttons, _button_mappings[button_mapping_index].button, pressed);
}
