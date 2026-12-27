#ifndef _LINK_LINKPORT_HPP
#define _LINK_LINKPORT_HPP

#include "stdlib.hpp"

/**
 * @brief The serial port and clock that SerialLink uses. No method may wait.
 */
class LinkPort {
  public:
    virtual ~LinkPort() {}

    /** @brief Take up to max bytes that have already arrived. @return How many were taken */
    virtual size_t Read(uint8_t *buffer, size_t max) = 0;
    /** @brief How many bytes Write() can take right now */
    virtual size_t Writable() = 0;
    /** @param length At most Writable() */
    virtual void Write(const uint8_t *buffer, size_t length) = 0;
    virtual uint32_t Millis() = 0;
};

#endif
