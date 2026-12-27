#include "comms/RemapperDrive.hpp"

#include <Adafruit_TinyUSB.h>
#include <remapper_drive_image.hpp>
#include <string.h>

// TinyUSB calls these from an interrupt, so they must never wait. Saving a config cannot get in the
// way of reading the image: interrupts are off while flash is being written.

static int32_t read_drive(uint32_t sector, void *buffer, uint32_t size) {
    if (sector >= remapper_drive_sector_count ||
        size > (remapper_drive_sector_count - sector) * remapper_drive_sector_size) {
        return -1;
    }
    // The image stops after the page. The rest of the drive is empty.
    const uint32_t start = sector * remapper_drive_sector_size;
    uint32_t stored = 0;
    if (start < sizeof(remapper_drive_image)) {
        stored = sizeof(remapper_drive_image) - start;
        stored = stored < size ? stored : size;
        memcpy(buffer, remapper_drive_image + start, stored);
    }
    memset((uint8_t *)buffer + stored, 0, size - stored);
    return size;
}

static int32_t refuse_write(uint32_t, uint8_t *, uint32_t) {
    return -1;
}

static bool is_writable() {
    return false;
}

void remapper_drive::begin() {
    static Adafruit_USBD_MSC drive;
    drive.setID("HayBox", "Schism Remapper", "1.0");
    drive.setCapacity(remapper_drive_sector_count, remapper_drive_sector_size);
    drive.setReadWriteCallback(read_drive, refuse_write, nullptr);
    drive.setWritableCallback(is_writable);
    drive.setUnitReady(true);
    drive.begin();
}
