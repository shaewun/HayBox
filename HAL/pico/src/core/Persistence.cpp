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

#include "core/Persistence.hpp"

#include "core/ConfigManager.hpp"
#include "stdlib.hpp"
#include "util/config_codec.hpp"

#include <CRC32.h>
#include <LittleFS.h>
#include <memory>
#include <new>
#include <pb_encode.h>

Persistence::Persistence() {
    LittleFS.begin();
}

Persistence::~Persistence() {
    LittleFS.end();
}

bool Persistence::SaveConfig(Config &config) {
    size_t length;
    if (!pb_get_encoded_size(&length, Config_fields, &config)) {
        return false;
    }
    std::unique_ptr<uint8_t[]> encoded(new (std::nothrow) uint8_t[length]);
    if (!encoded) {
        return false;
    }
    pb_ostream_t ostream = pb_ostream_from_buffer(encoded.get(), length);
    if (!pb_encode(&ostream, Config_fields, &config)) {
        return false;
    }
    return SaveEncoded(encoded.get(), ostream.bytes_written);
}

bool Persistence::SaveEncoded(const uint8_t *encoded, size_t length) {
    // Opening a file for writing empties it right away, so writing over the saved config would lose
    // it if the write failed or the controller was unplugged. Write a second file instead and only
    // swap them, which LittleFS does in one step, when that file is known to be good.
    if (!WriteConfigFile(new_config_filename, encoded, length)) {
        LittleFS.remove(new_config_filename);
        return false;
    }
    return LittleFS.rename(new_config_filename, config_filename);
}

bool Persistence::WriteConfigFile(const char *filename, const uint8_t *encoded, size_t length) {
    File file = LittleFS.open(filename, "w");
    if (!file) {
        return false;
    }

    const ConfigHeader header = {
        .config_size = (uint32_t)length,
        .config_crc = CRC32::calculate(encoded, length),
    };
    const bool written =
        file.write((const uint8_t *)&header, sizeof(ConfigHeader)) == sizeof(ConfigHeader) &&
        file.write(encoded, length) == length;
    file.close();
    if (!written) {
        return false;
    }

    // Closing a file does not report errors, so read it back.
    file = LittleFS.open(filename, "r");
    if (!file) {
        return false;
    }
    const bool is_valid = file.size() == config_offset + length && CheckSavedConfig(file);
    file.close();
    return is_valid;
}

size_t Persistence::LoadEncoded(uint8_t *buffer, size_t capacity) {
    File config_file = LittleFS.open(config_filename, "r");
    if (!config_file) {
        return 0;
    }

    size_t length = 0;
    if (CheckSavedConfig(config_file) && config_file.seek(config_offset)) {
        length = config_file.size() - config_offset;
        if (length > capacity || config_file.read(buffer, length) != (int)length) {
            length = 0;
        }
    }
    config_file.close();
    return length;
}

bool Persistence::LoadConfig(Config &config) {
    std::unique_ptr<uint8_t[]> encoded(
        new (std::nothrow) uint8_t[ConfigManager::max_encoded_size]
    );
    std::unique_ptr<Config> loaded_config(new (std::nothrow) Config);
    if (!encoded || !loaded_config) {
        return false;
    }

    const size_t length = LoadEncoded(encoded.get(), ConfigManager::max_encoded_size);
    char error[ConfigManager::max_error_length];
    if (length == 0 ||
        !decode_config(encoded.get(), length, *loaded_config, error, sizeof(error))) {
        return false;
    }

    // Decoding overwrites its target even if it fails, so config is only touched now.
    config = *loaded_config;
    return true;
}

bool Persistence::LoadOrCreateConfig(Config &config) {
    if (LoadConfig(config)) {
        return true;
    }
    if (!LittleFS.exists(config_filename)) {
        SaveConfig(config);
    }
    return false;
}

bool Persistence::CheckSavedConfig() {
    // Open file to load config data from.
    File config_file = LittleFS.open(config_filename, "r");
    if (!config_file) {
        return false;
    }

    bool is_valid = CheckSavedConfig(config_file);
    config_file.close();
    return is_valid;
}

bool Persistence::CheckSavedConfig(File &config_file) {
    size_t file_size = config_file.size();

    // Read file header.
    ConfigHeader header;
    size_t bytes_read = config_file.read((uint8_t *)&header, sizeof(ConfigHeader));
    if (bytes_read < sizeof(ConfigHeader)) {
        return false;
    }

    // Validate config length.
    size_t config_size = file_size - config_offset;
    if (config_size != header.config_size) {
        return false;
    }

    // Calculate CRC for file contents and compare with CRC in header.
    CRC32 crc;
    int value;
    while ((value = config_file.read()) != -1) {
        crc.update((uint8_t)value);
    }
    if (crc.finalize() != header.config_crc) {
        return false;
    }

    return true;
}

Persistence persistence;