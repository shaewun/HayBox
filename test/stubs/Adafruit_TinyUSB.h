#pragma once

#include <Arduino.h>
#include <deque>
#include <hardware/sync.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

enum {
    HID_KEY_A = 0x04, HID_KEY_B, HID_KEY_C, HID_KEY_D, HID_KEY_E, HID_KEY_F, HID_KEY_G, HID_KEY_H,
    HID_KEY_I, HID_KEY_J, HID_KEY_K, HID_KEY_L, HID_KEY_M, HID_KEY_N, HID_KEY_O, HID_KEY_P,
    HID_KEY_Q, HID_KEY_R, HID_KEY_S, HID_KEY_T, HID_KEY_U, HID_KEY_V, HID_KEY_W,
    HID_KEY_0 = 0x27, HID_KEY_ESCAPE = 0x29, HID_KEY_PERIOD = 0x37,
    HID_KEY_ARROW_RIGHT = 0x4F, HID_KEY_ARROW_LEFT, HID_KEY_ARROW_DOWN, HID_KEY_ARROW_UP,
    HID_KEY_SHIFT_LEFT = 0xE1,
};

namespace fake {
    /*
     * The USB serial port, seen from the firmware. Like the real one, write() waits when the buffer is
     * full. A test cannot wait, so it counts that instead: nothing on the link may ever do it.
     */
    class UsbSerial {
      public:
        std::deque<uint8_t> to_device;
        std::vector<uint8_t> to_host;
        bool host_has_port_open = true;
        size_t room = 256;
        size_t most_read_at_once = 0;
        size_t most_written_at_once = 0;
        int writes_that_would_wait = 0;

        void begin(unsigned long) {}
        void end() {}
        bool dtr() { return host_has_port_open; }
        int available() { return to_device.size(); }
        int availableForWrite() { return room; }
        void flush() { require_usb_lock(); }

        // Without UsbLock, this call can freeze a real controller. Stop every test that makes one.
        static void require_usb_lock() {
            if (usb_locks_held == 0) {
                fprintf(stderr, "USB used without UsbLock\n");
                abort();
            }
        }

        size_t read(uint8_t *buffer, size_t size) {
            require_usb_lock();
            size_t count = 0;
            while (count < size && !to_device.empty()) {
                buffer[count++] = to_device.front();
                to_device.pop_front();
            }
            if (count > most_read_at_once)
                most_read_at_once = count;
            return count;
        }

        size_t write(const uint8_t *buffer, size_t size) {
            require_usb_lock();
            if (!host_has_port_open)
                return 0;
            if (size > room)
                writes_that_would_wait++;
            if (size > most_written_at_once)
                most_written_at_once = size;
            to_host.insert(to_host.end(), buffer, buffer + size);
            return size;
        }
        size_t write(uint8_t byte) { return write(&byte, 1); }
        size_t print(const char *text) { return write((const uint8_t *)text, strlen(text)); }
    };
}

inline fake::UsbSerial Serial;

/** @brief Remembers what the firmware told it, so that a test can read the drive like a host */
class Adafruit_USBD_MSC {
  public:
    typedef int32_t (*read_callback_t)(uint32_t lba, void *buffer, uint32_t bufsize);
    typedef int32_t (*write_callback_t)(uint32_t lba, uint8_t *buffer, uint32_t bufsize);

    void setID(const char *, const char *, const char *) {}
    void setCapacity(uint32_t count, uint16_t size) {
        block_count = count;
        block_size = size;
    }
    void setReadWriteCallback(read_callback_t read_cb, write_callback_t write_cb, void (*)()) {
        read = read_cb;
        write = write_cb;
    }
    void setWritableCallback(bool (*callback)()) { writable = callback; }
    void setUnitReady(bool is_ready) { ready = is_ready; }
    bool begin() {
        plugged_in = this;
        return true;
    }

    uint32_t block_count = 0;
    uint16_t block_size = 0;
    read_callback_t read = nullptr;
    write_callback_t write = nullptr;
    bool (*writable)() = nullptr;
    bool ready = false;

    // What the host sees, or null if there is no drive.
    static inline Adafruit_USBD_MSC *plugged_in = nullptr;
};
