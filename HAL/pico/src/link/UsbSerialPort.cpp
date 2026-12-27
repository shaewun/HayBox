#include "link/UsbSerialPort.hpp"

#include <Adafruit_TinyUSB.h>
#include <UsbLock.hpp>

size_t UsbSerialPort::Read(uint8_t *buffer, size_t max) {
    UsbLock lock;
    return Serial.read(buffer, max);
}

size_t UsbSerialPort::Writable() {
    // Serial.write() silently drops data while the host does not have the port open.
    return Serial.dtr() ? Serial.availableForWrite() : 0;
}

void UsbSerialPort::Write(const uint8_t *buffer, size_t length) {
    // The caller never sends more than Writable(), so this cannot wait for room.
    UsbLock lock;
    Serial.write(buffer, length);
    Serial.flush();
}

uint32_t UsbSerialPort::Millis() {
    return millis();
}
