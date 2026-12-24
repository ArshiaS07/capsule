// Bytes as hexadecimal digits, as the test data and the examples of docs/protocol.md have them.
#pragma once

#include <charconv>
#include <cstdint>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <vector>

inline std::string hex(std::span<const std::uint8_t> bytes)
{
    std::string digits;
    for (const std::uint8_t byte : bytes) {
        digits += std::format("{:02x}", byte);
    }
    return digits;
}

inline void read_hex(const std::string &digits, std::span<std::uint8_t> bytes)
{
    const char *digit = digits.data();
    for (std::uint8_t &byte : bytes) {
        std::from_chars(digit, digit + 2, byte, 16);
        digit += 2;
    }
}

/// The payload that docs/protocol.md shows for a message.
inline std::vector<std::uint8_t> example(const std::string &message)
{
    std::vector<std::uint8_t> payload;
    std::ifstream             protocol(REPOSITORY "/docs/protocol.md");
    for (std::string line; std::getline(protocol, line);) {
        if (line.starts_with(message + " = ")) {
            const std::string digits = line.substr(message.size() + 3);
            payload.resize(digits.size() / 2);
            read_hex(digits, payload);
        }
    }
    return payload;
}
