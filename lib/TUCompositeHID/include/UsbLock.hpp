#ifndef _USBLOCK_HPP
#define _USBLOCK_HPP

#include <hardware/sync.h>
#include <stdint.h>

/**
 * @brief Holds off interrupts while it exists. Needed around every TinyUSB call that sends or receives.
 *
 * TinyUSB takes a mutex while it claims an endpoint. On this core it also runs from an interrupt, which
 * takes the same mutex. If the interrupt arrives while the main loop holds it, the interrupt waits for
 * a main loop that cannot run, and the controller freezes until it is unplugged. An interrupt that
 * arrives during the lock is not lost. It runs as soon as the lock is gone.
 *
 * Never wait for USB while holding this, because USB cannot make progress. Check that the endpoint is
 * ready, or that there is room, before taking it.
 */
class UsbLock {
  public:
    UsbLock() : _interrupts(save_and_disable_interrupts()) {}
    ~UsbLock() { restore_interrupts(_interrupts); }

    UsbLock(const UsbLock &) = delete;
    UsbLock &operator=(const UsbLock &) = delete;

  private:
    const uint32_t _interrupts;
};

#endif
