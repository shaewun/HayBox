#pragma once

#include <stdint.h>

class TwoWire {
  public:
    void begin() {}
    void end() {}
    void setClock(uint32_t) {}
};

inline TwoWire Wire;
