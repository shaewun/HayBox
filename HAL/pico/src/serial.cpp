#include "serial.hpp"

#include "stdlib.hpp"

#include <Adafruit_TinyUSB.h>
#include <UsbLock.hpp>
#include <string.h>

namespace serial {
    void init(unsigned long baudrate) {
        Serial.begin(baudrate);
    }

    void close() {
        Serial.end();
    }

    void print(const char *string) {
        write((uint8_t *)string, strlen(string));
    }

    void write(uint8_t byte) {
        write(&byte, 1);
    }

    void write(uint8_t *bytes, size_t len) {
        // Any waiting for room happens outside of the lock. Without a listener, the data is dropped.
        while (len > 0 && Serial.dtr()) {
            const size_t room = Serial.availableForWrite();
            const size_t count = len < room ? len : room;
            if (count > 0) {
                UsbLock lock;
                Serial.write(bytes, count);
            }
            bytes += count;
            len -= count;
        }
    }

    int available_for_write() {
        return Serial.availableForWrite();
    }
}