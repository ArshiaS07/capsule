#include "lsm6dsv16x.h"

#include "readings.test.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

using testing::ElementsAre;
using testing::ElementsAreArray;
using testing::SizeIs;

namespace
{

std::uint8_t low(int value)
{
    return static_cast<std::uint8_t>(value & 0xFF);
}

std::uint8_t high(int value)
{
    return static_cast<std::uint8_t>(value >> 8 & 0xFF);
}

/// A header of the running sensor, with these values in 1Bh and 1Ch, and in 20h and 21h.
lsm_header_t header(std::uint8_t status1, std::uint8_t status2, int temperature = 0)
{
    lsm_header_t header{};
    std::ranges::copy(LSM_SETTINGS, header.settings);
    std::ranges::copy(std::to_array({status1, status2}), header.fifo_status);
    std::ranges::copy(std::to_array({low(temperature), high(temperature)}), header.temperature);
    return header;
}

lsm_status_t status(const lsm_header_t &header)
{
    return lsm_status(&header);
}

TEST(LsmStart, SwitchesOnTheSensorsAndThenTheQueue)
{
    std::array<std::uint8_t, 1 + LSM_SETTINGS_COUNT> prepared{};
    lsm_prepare(prepared.data());
    EXPECT_EQ(prepared.front(), LSM_HEADER);

    const auto settings = std::span{prepared}.subspan(1);
    const auto setting = [&](int address) { return settings.begin() + (address - LSM_HEADER); };
    EXPECT_EQ(*setting(0x0A), 0x00) << "queue off";
    EXPECT_EQ(*setting(0x10), 0x30) << "accelerometer off";
    EXPECT_EQ(*setting(0x11), 0x30) << "gyroscope off";

    const auto write = [&](std::span<const std::uint8_t> bytes) {
        std::ranges::copy(bytes.subspan(1), setting(bytes.front()));
    };
    write(LSM_SWITCH_ON);
    write(LSM_OPEN_QUEUE);
    EXPECT_THAT(settings, ElementsAreArray(LSM_SETTINGS));
}

TEST(LsmStatus, HasTheWordsInTheQueue)
{
    EXPECT_EQ(status(header(0, 0)).words, 0);
    EXPECT_EQ(status(header(0xFF, 0x00)).words, 255);
    EXPECT_EQ(status(header(0x02, 0x01)).words, 258);
    EXPECT_EQ(status(header(16, 0xFE)).words, 16) << "the other bits do not belong to it";
}

TEST(LsmStatus, KnowsThatTheQueueWasFull)
{
    EXPECT_FALSE(status(header(16, 0xF7)).overflowed);
    EXPECT_TRUE(status(header(16, 0x08)).overflowed);
}

TEST(LsmStatus, HasTheTemperature)
{
    EXPECT_FLOAT_EQ(status(header(0, 0, 0)).temperature_c, 25);
    EXPECT_FLOAT_EQ(status(header(0, 0, 640)).temperature_c, 27.5F);
    EXPECT_FLOAT_EQ(status(header(0, 0, -6400)).temperature_c, 0);
}

TEST(LsmStatus, NoticesEveryBitOfTheSettings)
{
    EXPECT_TRUE(status(header(0xFF, 0xFF, -1)).settings_kept);
    lsm_header_t changed = header(16, 0);
    for (std::uint8_t &setting : changed.settings) {
        for (int bit = 0; bit < 8; ++bit) {
            setting ^= low(1 << bit);
            EXPECT_FALSE(status(changed).settings_kept)
                << "bit " << bit << " of register " << LSM_HEADER + (&setting - changed.settings);
            setting ^= low(1 << bit);
        }
    }
}

/// The recorded sensor had the settings of the firmware, so this also fails when they are changed.
TEST(LsmStatus, FitsTheRealSensor)
{
    const std::vector<Reading> readings = sensor_at_rest();
    ASSERT_THAT(readings, SizeIs(96));
    for (const Reading &reading : readings) {
        const lsm_status_t got = status(reading.header);
        ASSERT_TRUE(got.settings_kept);
        ASSERT_FALSE(got.overflowed);
        ASSERT_EQ(got.words, LSM_BURST_WORDS);
        ASSERT_NEAR(got.temperature_c, 25, 0.5);
    }
}

lsm_word_t word(int sensor, int count, int x, int y, int z)
{
    return {.tag = low(sensor << 3 | count << 1),
            .x = {low(x), high(x)},
            .y = {low(y), high(y)},
            .z = {low(z), high(z)}};
}

/// A burst whose values are all different: 0, -1, 2, -3 ... from the first word to the last.
lsm_burst_t burst(int first_count)
{
    lsm_burst_t burst{};
    for (int n = 0, count = first_count; auto &sample : burst.samples) {
        sample.gyro = word(1, count, n, -(n + 1), n + 2);
        sample.accel = word(2, count, -(n + 3), n + 4, -(n + 5));
        count = (count + 1) % 4;
        n += 6;
    }
    return burst;
}

TEST(LsmSamples, HaveEveryValueOfABurst)
{
    for (int first_count = 0; first_count < 4; ++first_count) {
        const lsm_burst_t sent = burst(first_count);
        lsm_samples_t     got{};
        ASSERT_TRUE(lsm_samples(&sent, &got));
        EXPECT_EQ(got.first_count, first_count);
        for (int n = 0; const lsm_sample_t &sample : got.samples) {
            EXPECT_THAT(sample.gyro, ElementsAre(n, -(n + 1), n + 2));
            EXPECT_THAT(sample.accel, ElementsAre(-(n + 3), n + 4, -(n + 5)));
            n += 6;
        }
    }
}

TEST(LsmSamples, RefuseAWrongTag)
{
    lsm_samples_t got{};
    lsm_burst_t   changed = burst(2);
    for (auto &sample : changed.samples) {
        for (std::uint8_t *tag : {&sample.gyro.tag, &sample.accel.tag}) {
            for (int bit = 0; bit < 8; ++bit) {
                *tag ^= low(1 << bit);
                EXPECT_EQ(lsm_samples(&changed, &got), bit == 0) << "bit 0 is not documented";
                *tag ^= low(1 << bit);
            }
        }
    }
}

TEST(LsmSamples, RefuseABurstThatBeginsOneWordLate)
{
    lsm_burst_t late = sensor_at_rest().front().burst;
    const auto  bytes = bytes_of(late);
    std::ranges::rotate(bytes, bytes.begin() + sizeof(lsm_word_t));
    lsm_samples_t got{};
    EXPECT_FALSE(lsm_samples(&late, &got));
}

TEST(LsmMotion, IsInRadiansAndMetres)
{
    const lsm_sample_t sample{.gyro = {1000, 0, -28571}, .accel = {-1000, 0, 4098}};
    const motion_t     motion = lsm_motion(&sample);
    EXPECT_NEAR(motion.rate.x, 0.610865, 1e-6) << "35 deg/s";
    EXPECT_EQ(motion.rate.y, 0);
    EXPECT_NEAR(motion.rate.z, -17.45303, 2e-5) << "999.985 deg/s";
    EXPECT_NEAR(motion.force.x, -2.392823, 1e-6) << "0.244 g";
    EXPECT_EQ(motion.force.y, 0);
    EXPECT_NEAR(motion.force.z, 9.805787, 1e-5);
}

TEST(LsmMotion, OfTheRealSensorIsGravity)
{
    for (const Reading &reading : sensor_at_rest()) {
        lsm_samples_t got{};
        ASSERT_TRUE(lsm_samples(&reading.burst, &got));
        ASSERT_EQ(got.first_count, 0);
        for (const lsm_sample_t &sample : got.samples) {
            const motion_t motion = lsm_motion(&sample);
            EXPECT_NEAR(std::hypot(motion.force.x, motion.force.y, motion.force.z), 9.81, 0.15);
            EXPECT_LT(std::hypot(motion.rate.x, motion.rate.y, motion.rate.z), 0.02);
            EXPECT_EQ(lsm_clipped(&sample), 0);
        }
    }
}

TEST(LsmClipped, HasOneBitForEachAxis)
{
    const auto clipped = [](lsm_sample_t sample) { return lsm_clipped(&sample); };
    EXPECT_EQ(clipped({{28570, -28570, 28570}, {32766, -32766, 32766}}), 0);
    EXPECT_EQ(clipped({{28571, 0, 0}, {}}), 1 << 0);
    EXPECT_EQ(clipped({{0, -28571, 0}, {}}), 1 << 1);
    EXPECT_EQ(clipped({{0, 0, 32767}, {}}), 1 << 2);
    EXPECT_EQ(clipped({{}, {32767, 0, 0}}), 1 << 3);
    EXPECT_EQ(clipped({{}, {0, -32767, 0}}), 1 << 4);
    EXPECT_EQ(clipped({{}, {0, 0, -32768}}), 1 << 5);
    EXPECT_EQ(clipped({{-32768, 32767, -32768}, {32767, -32768, 32767}}), 0b111111);
}

} // namespace
