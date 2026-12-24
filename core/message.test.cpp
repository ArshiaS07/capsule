#include "message.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <format>
#include <fstream>
#include <span>
#include <string>

namespace
{

/// The bytes of a message, as docs/protocol.md shows them.
std::string example(const std::string &name)
{
    std::ifstream protocol(REPOSITORY "/docs/protocol.md");
    for (std::string line; std::getline(protocol, line);) {
        if (line.starts_with(name + " = ")) {
            return line.substr(name.size() + 3);
        }
    }
    return "missing";
}

std::string hex(std::span<const std::uint8_t> bytes)
{
    std::string digits;
    for (const std::uint8_t byte : bytes) {
        digits += std::format("{:02x}", byte);
    }
    return digits;
}

TEST(Message, WritesTheIncrementOfTheProtocol)
{
    const increment_t increment{
        .end_ns = 734'117'591'000,
        .duration_ns = 2'500'000,
        .clipped = 1 << 1 | 1 << 3,
        .delta = {.angle = {0.001F, -0.002F, 0.003F}, .velocity = {0.01F, -0.02F, 0.0245F}},
        .temperature_c = 24.25F};
    std::array<std::uint8_t, MESSAGE_INCREMENT_BYTES> out{};
    message_put_increment(out.data(), &increment);
    EXPECT_EQ(hex(out), example("INCREMENT"));
}

TEST(Message, WritesTheStatusOfTheProtocol)
{
    status_t status{.time_ns = 735'000'000'000,
                    .build = 0x264D1E69,
                    .start_reason = START_WATCHDOG,
                    .counts = {.bursts = 292'117, .stops = {}, .most_words = 38},
                    .sensor_starts = 21,
                    .not_sent = 70'000};
    status.counts.stops[ACQ_OVERFLOW] = 2;
    status.counts.stops[ACQ_FAILURE] = 3;
    status.counts.stops[ACQ_REFUSED] = 4;
    status.counts.stops[ACQ_WRONG_SETTINGS] = 5;
    status.counts.stops[ACQ_OUT_OF_STEP] = 6;
    std::array<std::uint8_t, MESSAGE_STATUS_BYTES> out{};
    message_put_status(out.data(), &status);
    EXPECT_EQ(hex(out), example("STATUS"));
}

} // namespace
