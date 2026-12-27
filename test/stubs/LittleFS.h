#pragma once

#include <Arduino.h>
#include <map>
#include <string>
#include <vector>

namespace fake {
    /*
     * Flash that can lose power. After steps_until_power_cut more changes, no change gets through.
     *
     * Opening a file for writing empties it right away, like the real LittleFS does.
     */
    struct Flash {
        std::map<std::string, std::vector<uint8_t>> files;
        int steps_until_power_cut = -1; // -1 means never

        bool CanChange() {
            if (steps_until_power_cut < 0)
                return true;
            if (steps_until_power_cut == 0)
                return false;
            steps_until_power_cut--;
            return true;
        }
    };
    inline Flash flash;
}

class File {
  public:
    File() {}
    File(const std::string &name, bool writing) : _open(true), _writing(writing), _name(name) {}

    explicit operator bool() const { return _open; }
    size_t size() const { return Data().size(); }
    bool seek(size_t position) {
        _position = position;
        return position <= size();
    }
    int read() { return _position < size() ? Data()[_position++] : -1; }
    int read(uint8_t *buffer, size_t length) {
        size_t count = 0;
        while (count < length && _position < size())
            buffer[count++] = Data()[_position++];
        return count;
    }
    size_t write(const uint8_t *buffer, size_t length) {
        if (!_writing || !fake::flash.CanChange())
            return 0;
        // A power cut can come halfway through a write.
        if (fake::flash.steps_until_power_cut == 0)
            length /= 2;
        std::vector<uint8_t> &data = fake::flash.files[_name];
        data.insert(data.end(), buffer, buffer + length);
        return length;
    }
    void close() { _open = false; }

  private:
    const std::vector<uint8_t> &Data() const { return fake::flash.files[_name]; }

    bool _open = false;
    bool _writing = false;
    std::string _name;
    size_t _position = 0;
};

class FakeLittleFS {
  public:
    bool begin() { return true; }
    void end() {}
    bool exists(const char *name) { return fake::flash.files.count(name) > 0; }
    File open(const char *name, const char *mode) {
        if (mode[0] == 'r')
            return exists(name) ? File(name, false) : File();
        if (!fake::flash.CanChange())
            return File();
        fake::flash.files[name].clear();
        return File(name, true);
    }
    bool remove(const char *name) {
        return fake::flash.CanChange() && fake::flash.files.erase(name) > 0;
    }
    bool rename(const char *from, const char *to) {
        if (!exists(from) || !fake::flash.CanChange())
            return false;
        fake::flash.files[to] = fake::flash.files[from];
        fake::flash.files.erase(from);
        return true;
    }
};

inline FakeLittleFS LittleFS;
