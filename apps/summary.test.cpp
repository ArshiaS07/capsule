#include "summary.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <initializer_list>

using namespace capsule;
using namespace std::chrono_literals;
using testing::ElementsAre;
using testing::FieldsAre;
using testing::FloatEq;
using testing::IsEmpty;

namespace {

Summary summary_of(std::initializer_list<Message> messages) {
    Summary summary;
    for (const Message& message : messages) {
        add(summary, message);
    }
    return summary;
}

/// An increment at rest.
Increment ending_at(std::chrono::nanoseconds end) {
    return {.end = ChipTime(end),
            .duration = 2'500us,
            .clipped = {},
            .angle = {},
            .velocity = {0, 0, 0.0245F},
            .temperature = 25};
}

Status report(std::uint32_t sensor_starts, std::uint16_t most_words) {
    return {.time = {},
            .build = 0x55b7af9e,
            .start_reason = StartReason::power,
            .rate = 3200,
            .samples_per_increment = 8,
            .gyro_range = 1000,
            .accel_range = 8,
            .most_words = most_words,
            .bursts = 0,
            .overflows = 0,
            .failures = 0,
            .refused = 0,
            .wrong_settings = 0,
            .out_of_step = 0,
            .sensor_starts = sensor_starts,
            .not_sent = 0};
}

TEST(Summary, SaysThatNothingIsMissing) {
    const Summary summary = summary_of({ending_at(10ms), ending_at(12'500us), ending_at(15ms)});
    EXPECT_EQ(summary.increments, 3);
    EXPECT_EQ(summary.start, ChipTime(7'500us));
    EXPECT_EQ(summary.end, ChipTime(15ms));
    EXPECT_THAT(summary.holes, IsEmpty());
}

TEST(Summary, FindsTheHoles) {
    const Summary summary = summary_of({ending_at(10ms), ending_at(15ms), ending_at(17'500us),
                                        ending_at(320ms), ending_at(322'500us)});
    EXPECT_EQ(summary.increments, 5);
    EXPECT_EQ(summary.end, ChipTime(322'500us));
    EXPECT_THAT(summary.holes, ElementsAre(FieldsAre(ChipTime(10ms), ChipTime(12'500us)),
                                           FieldsAre(ChipTime(17'500us), ChipTime(317'500us))));
}

TEST(Summary, FindsTheLargestValues) {
    Increment turned = ending_at(10ms);
    turned.angle = {0.003F, -0.004F, 0};
    Increment pushed = ending_at(12'500us);
    pushed.velocity = {0.1F, -0.1F, 0.05F};
    const Summary summary = summary_of({ending_at(7'500us), turned, pushed, ending_at(15ms)});
    EXPECT_THAT(summary.fastest, FloatEq(2));
    EXPECT_THAT(summary.hardest, FloatEq(60));
}

TEST(Summary, KnowsTheAxesAtTheEndOfTheirRange) {
    Increment x = ending_at(10ms);
    x.clipped = 0b000001;
    Increment two = ending_at(12'500us);
    two.clipped = 0b100001;
    const Summary summary = summary_of({x, two, ending_at(15ms)});
    EXPECT_EQ(summary.clipped, 2);
    EXPECT_EQ(summary.clipped_axes, 0b100001);
}

TEST(Summary, HasTheRangeOfTheTemperature) {
    Increment cold = ending_at(10ms);
    cold.temperature = -3;
    Increment warm = ending_at(12'500us);
    warm.temperature = 26;
    const Summary summary = summary_of({warm, cold, ending_at(15ms)});
    EXPECT_EQ(summary.coldest, -3);
    EXPECT_EQ(summary.warmest, 26);
}

TEST(Summary, KeepsTheFirstAndTheLastReport) {
    EXPECT_FALSE(summary_of({ending_at(10ms)}).first);

    const Summary summary = summary_of({report(2, 0), report(3, 90), report(4, 16)});
    EXPECT_EQ(summary.reports, 3);
    EXPECT_EQ(summary.first.value().sensor_starts, 2);
    EXPECT_EQ(summary.last.value().sensor_starts, 4);
    EXPECT_EQ(summary.most_words, 90);
}

}  // namespace
