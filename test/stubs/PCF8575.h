#pragma once

#include <Wire.h>
#include <stdint.h>

#define PCF8575_OK 0x00
#define PCF8575_I2C_ERROR 0x82

namespace fake {
    // Bits of the I/O expander that are pulled low, meaning buttons that are held.
    inline uint16_t expander_bits_held = 0;
    inline int expander_reads = 0;
    // How many reads fail from now on. -1 is all of them, which is what an unplugged half does.
    inline int expander_reads_to_fail = 0;
}

class PCF8575 {
  public:
    PCF8575(uint8_t, TwoWire *) {}
    bool begin() { return true; }
    // Like the real library, returns the last good value after a failure, which starts at 0. That
    // would mean every button is held.
    uint16_t read16() {
        fake::expander_reads++;
        if (fake::expander_reads_to_fail != 0) {
            if (fake::expander_reads_to_fail > 0)
                fake::expander_reads_to_fail--;
            _error = PCF8575_I2C_ERROR;
        } else {
            _last_good_value = ~fake::expander_bits_held;
        }
        return _last_good_value;
    }
    int lastError() {
        const int error = _error;
        _error = PCF8575_OK;
        return error;
    }

  private:
    uint16_t _last_good_value = 0;
    int _error = PCF8575_OK;
};
