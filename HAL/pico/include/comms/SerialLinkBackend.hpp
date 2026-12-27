#ifndef _COMMS_SERIALLINKBACKEND_HPP
#define _COMMS_SERIALLINKBACKEND_HPP

#include "comms/B0XXInputViewer.hpp"
#include "core/CommunicationBackend.hpp"
#include "core/ConfigManager.hpp"
#include "link/SerialLink.hpp"
#include "link/UsbSerialPort.hpp"

#include <config.pb.h>

/**
 * @brief Secondary backend for normal USB play. Shares the serial port between the B0XX input viewer
 * and the remapper link.
 */
class SerialLinkBackend : public CommunicationBackend {
  public:
    SerialLinkBackend(
        InputState &inputs,
        InputSource **input_sources,
        size_t input_source_count,
        Config &config,
        const Config &default_config
    );

    /** @brief Set all backends that run a game mode, with the primary one first */
    void AttachBackends(CommunicationBackend **backends, size_t backends_count);
    void SendReport();

  private:
    B0XXInputViewer _viewer;
    UsbSerialPort _port;
    ConfigManager _config_manager;
    SerialLink _link;
};

#endif
