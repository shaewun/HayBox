#ifndef _COMMS_REMAPPERDRIVE_HPP
#define _COMMS_REMAPPERDRIVE_HPP

namespace remapper_drive {
    /** @brief Set by a board that opens the drive with a button hold, so that the page can say so */
    inline bool offered = false;

    /**
     * @brief Show up as a small read-only USB drive with the remapper page on it, next to the USB
     * interfaces that exist already.
     *
     * Call this right after creating the DInput backend, before the host asks what is plugged in. It
     * has to come after it: Windows remembers a driver for each interface number, and this way the
     * interfaces of normal DInput play keep theirs.
     */
    void begin();
}

#endif
