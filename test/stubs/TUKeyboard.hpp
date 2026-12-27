#pragma once

#include <Adafruit_TinyUSB.h>
#include <Arduino.h>
#include <set>

namespace fake {
    // The keys that the host sees as held.
    inline std::set<uint8_t> keys_held_on_host;
}

class TUKeyboard {
  public:
    static void registerDescriptor() {}
    void begin() {}
    void setPressed(uint8_t keycode, bool pressed) {
        if (pressed)
            _held.insert(keycode);
        else
            _held.erase(keycode);
    }
    void releaseAll() { _held.clear(); }
    void sendState() { fake::keys_held_on_host = _held; }

  private:
    std::set<uint8_t> _held;
};
