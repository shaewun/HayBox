#ifndef _LINK_USBSERIALPORT_HPP
#define _LINK_USBSERIALPORT_HPP

#include "link/LinkPort.hpp"

/**
 * @brief The USB CDC serial port.
 */
class UsbSerialPort : public LinkPort {
  public:
    size_t Read(uint8_t *buffer, size_t max);
    size_t Writable();
    void Write(const uint8_t *buffer, size_t length);
    uint32_t Millis();
};

#endif
