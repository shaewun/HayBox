/*
 * This file is part of HayBox
 * Copyright (C) 2024 Jonathan Haylett
 *
 * HayBox is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef _COMMS_CONFIGURATORBACKEND_HPP
#define _COMMS_CONFIGURATORBACKEND_HPP

#include "core/CommunicationBackend.hpp"
#include "core/ConfigManager.hpp"
#include "link/SerialLink.hpp"
#include "link/UsbSerialPort.hpp"

#include <config.pb.h>

/**
 * @brief Runs only the remapper link, without a game mode or controller reports.
 */
class ConfiguratorBackend : public CommunicationBackend {
  public:
    ConfiguratorBackend(
        InputState &inputs,
        InputSource **input_sources,
        size_t input_source_count,
        Config &config,
        const Config &default_config
    );
    CommunicationBackendId BackendId();
    void SendReport();

  private:
    UsbSerialPort _port;
    ConfigManager _config_manager;
    SerialLink _link;
};

#endif
