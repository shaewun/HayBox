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

#ifndef _CORE_PERSISTENCE_HPP
#define _CORE_PERSISTENCE_HPP

#include "core/ConfigStorage.hpp"

#include <LittleFS.h>
#include <config.pb.h>

class Persistence : public ConfigStorage {
  public:
    typedef struct _ConfigHeader {
        uint32_t config_size = 0;
        uint32_t config_crc = 0;
    } ConfigHeader;

    Persistence();
    ~Persistence();

    bool SaveConfig(Config &config);

    /**
     * @brief Load the saved config. If this fails, config is left as it was.
     */
    bool LoadConfig(Config &config);

    /**
     * @brief Load the saved config, or save the given one if nothing was ever saved.
     *
     * A saved config that cannot be used is left in flash, so that it can still be backed up. The
     * controller then runs on the config that was passed in.
     *
     * @return Whether config was loaded from flash
     */
    bool LoadOrCreateConfig(Config &config);

    bool CheckSavedConfig();

    size_t LoadEncoded(uint8_t *buffer, size_t capacity) override;
    bool SaveEncoded(const uint8_t *encoded, size_t length) override;

    static constexpr size_t config_offset = sizeof(ConfigHeader);

  private:
    static constexpr char config_filename[] = "config.bin";
    static constexpr char new_config_filename[] = "config.new";

    bool CheckSavedConfig(File &config_file);
    bool WriteConfigFile(const char *filename, const uint8_t *encoded, size_t length);
};

extern Persistence persistence;

#endif