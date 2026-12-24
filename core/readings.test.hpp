// What the sensor sent while it lay on a table, from testdata/sensor-at-rest.txt.
#pragma once

#include "lsm6dsv16x.h"

#include <charconv>
#include <cstdint>
#include <fstream>
#include <span>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

struct Reading {
    std::uint64_t read_ns; ///< When the header had been read. The first one was read at 0.
    lsm_header_t  header;
    lsm_burst_t   burst;
};

/// The bytes of something that comes from the sensor as it is.
template <typename T>
    requires std::is_trivially_copyable_v<T>
std::span<std::uint8_t, sizeof(T)> bytes_of(T &object)
{
    return std::span<std::uint8_t, sizeof(T)>(reinterpret_cast<std::uint8_t *>(&object), sizeof(T));
}

inline void read_hex(const std::string &digits, std::span<std::uint8_t> bytes)
{
    const char *digit = digits.data();
    for (std::uint8_t &byte : bytes) {
        std::from_chars(digit, digit + 2, byte, 16);
        digit += 2;
    }
}

inline std::vector<Reading> sensor_at_rest()
{
    std::vector<Reading> readings;
    std::ifstream        file(REPOSITORY "/testdata/sensor-at-rest.txt");
    for (std::string line; std::getline(file, line);) {
        if (line.starts_with('#')) {
            continue;
        }
        Reading            reading{};
        std::string        header, burst;
        std::istringstream words(line);
        words >> reading.read_ns >> header >> burst;
        read_hex(header, bytes_of(reading.header));
        read_hex(burst, bytes_of(reading.burst));
        readings.push_back(reading);
    }
    return readings;
}
