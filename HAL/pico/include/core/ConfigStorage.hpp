#ifndef _CORE_CONFIGSTORAGE_HPP
#define _CORE_CONFIGSTORAGE_HPP

#include "stdlib.hpp"

/**
 * @brief Where the encoded config is kept while the controller is unplugged.
 */
class ConfigStorage {
  public:
    virtual ~ConfigStorage() {}

    /**
     * @return The length of the saved config, or 0 if there is none, it is damaged, or it does not
     * fit in the buffer
     */
    virtual size_t LoadEncoded(uint8_t *buffer, size_t capacity) = 0;

    /**
     * @return false if saving failed. The config that was saved before is then still there
     */
    virtual bool SaveEncoded(const uint8_t *encoded, size_t length) = 0;
};

#endif
