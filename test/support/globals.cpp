// What the board config and reboot.cpp define on a real controller.

#include "controller.hpp"
#include "reboot.hpp"

KeyboardMode *current_kb_mode = nullptr;

void reboot_firmware() {
    fake::firmware_reboots++;
}

void reboot_bootloader() {
    fake::bootloader_reboots++;
}
