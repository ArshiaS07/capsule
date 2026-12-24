#include "integrator.h"

#include "readings.test.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

namespace
{

constexpr int           kSearch = 16;           // bursts until the times are known
constexpr std::uint64_t kFirst = 1'000'000'000; // ns, time of sample 0

/// When sample n was taken.
constexpr std::uint64_t taken(int n)
{
    return kFirst + static_cast<std::uint64_t>(n) * LSM_PERIOD_NS;
}

/// A burst with what is known about it.
struct Burst {
    acq_full_t    full;
    lsm_samples_t samples;
};

using Sensor = std::function<lsm_sample_t(int)>; ///< Its sample n since the start.

/// Burst i, read as soon as it was complete.
Burst burst(const Sensor &sensor, int i)
{
    Burst burst{.full = {.read_ns = taken(8 * i + 7),
                         .status = {.words = LSM_BURST_WORDS,
                                    .overflowed = false,
                                    .settings_kept = true,
                                    .temperature_c = 30},
                         .buffer = 0,
                         .first = i == 0},
                .samples = {}};
    for (int n = 8 * i; lsm_sample_t &sample : burst.samples.samples) {
        sample = sensor(n++);
    }
    return burst;
}

integrator_result_t add(integrator_t &it, const Burst &burst, increment_t &out)
{
    return integrator_add(&it, &burst.full, &burst.samples, &out);
}

/// Adds the bursts from 0 to @p last and returns the increment of that one.
increment_t increment_of(const Sensor &sensor, int last, integrator_t &it)
{
    increment_t out{};
    for (int i = 0; i <= last; ++i) {
        const integrator_result_t result = add(it, burst(sensor, i), out);
        EXPECT_EQ(result, i < kSearch - 1 ? INTEGRATOR_SEARCHES : INTEGRATOR_DONE) << i;
    }
    return out;
}

increment_t increment_of(const Sensor &sensor, int last)
{
    integrator_t it{};
    return increment_of(sensor, last, it);
}

/// The first sample of an interval is the last one of the interval before.
TEST(Integrator, BeginsWhereTheLastIncrementHasEnded)
{
    const auto ramp = [](int n) {
        const auto value = static_cast<std::int16_t>(n);
        return lsm_sample_t{.gyro = {value, 0, 0}, .accel = {value, 0, 0}};
    };
    for (const int i : {15, 16, 40}) {
        const increment_t got = increment_of(ramp, i);
        const double      mean = 8 * i + 3; // from sample 8i-1 to 8i+7
        EXPECT_NEAR(got.delta.angle.x, mean * 35e-3 * M_PI / 180 * 2.5e-3, 1e-8) << i;
        EXPECT_NEAR(got.delta.velocity.x, mean * 0.244e-3 * 9.80665 * 2.5e-3, 1e-7) << i;
    }
}

TEST(Integrator, TellsTheIntervalAndTheTemperature)
{
    const increment_t got = increment_of([](int) { return lsm_sample_t{}; }, 20);
    EXPECT_EQ(got.end_ns, taken(8 * 20 + 7));
    EXPECT_EQ(got.duration_ns, 2'500'000);
    EXPECT_EQ(got.temperature_c, 30);
    EXPECT_EQ(got.clipped, 0);
}

/// If the reading is late, more is waiting. The increment is still the one of its own samples.
TEST(Integrator, KeepsTheTimesIfABurstIsReadLate)
{
    const auto   still = [](int) { return lsm_sample_t{}; };
    integrator_t it{};
    increment_t  got = increment_of(still, 20, it);
    for (int i = 21; i < 24; ++i) {
        Burst late = burst(still, i);
        late.full.read_ns = taken(8 * 24 + 1);
        late.full.status.words = static_cast<std::uint16_t>(2 * (8 * (24 - i) + 2));
        ASSERT_EQ(add(it, late, got), INTEGRATOR_DONE) << i;
        EXPECT_EQ(got.end_ns, taken(8 * i + 7));
    }
}

TEST(Integrator, MarksEveryIntervalThatASampleBelongsTo)
{
    const auto clipped_at = [](int at) {
        return [at](int n) {
            return n == at ? lsm_sample_t{.gyro = {0, 30000, 0}, .accel = {}} : lsm_sample_t{};
        };
    };
    constexpr int kGyroY = 1 << 1, kBurst = 20, kBegin = 8 * kBurst;
    EXPECT_EQ(increment_of(clipped_at(kBegin - 2), kBurst).clipped, 0);
    EXPECT_EQ(increment_of(clipped_at(kBegin - 1), kBurst).clipped, kGyroY) << "where it begins";
    EXPECT_EQ(increment_of(clipped_at(kBegin), kBurst).clipped, kGyroY);
    EXPECT_EQ(increment_of(clipped_at(kBegin + 7), kBurst).clipped, kGyroY) << "where it ends";
}

TEST(Integrator, NoticesMissingSamples)
{
    const auto   still = [](int) { return lsm_sample_t{}; };
    integrator_t it{};
    increment_t  got = increment_of(still, 20, it);

    integrator_t two = it, four = it;
    Burst        next = burst(still, 21);
    next.samples.first_count = 2;
    EXPECT_EQ(add(two, next, got), INTEGRATOR_OUT_OF_STEP) << "the sensor counts them";

    next = burst(still, 21);
    next.full.read_ns = taken(8 * 21 + 7 + 4);
    EXPECT_EQ(add(four, next, got), INTEGRATOR_OUT_OF_STEP) << "the times show it";
}

/// After a start the sensor may count from another number, and its samples have other times.
TEST(Integrator, BeginsAnewWhenTheSensorHasStarted)
{
    const auto   turning = [](int) { return lsm_sample_t{.gyro = {1000, 0, 0}, .accel = {}}; };
    integrator_t it{};
    increment_t  got = increment_of(turning, 20, it);
    for (int i = 0; i < kSearch; ++i) {
        Burst next = burst(turning, i);
        next.samples.first_count = 3;
        next.full.read_ns += 777'777;
        ASSERT_EQ(add(it, next, got), i < kSearch - 1 ? INTEGRATOR_SEARCHES : INTEGRATOR_DONE);
    }
    EXPECT_EQ(got.end_ns, taken(8 * kSearch - 1) + 777'777);
}

/// From the bytes of the sensor to the increments.
TEST(Integrator, MakesJoinedIncrementsOfTheRealSensor)
{
    integrator_t             it{};
    std::vector<increment_t> increments;
    for (bool first = true; const Reading &reading : sensor_at_rest()) {
        const acq_full_t full{.read_ns = reading.read_ns + kFirst,
                              .status = lsm_status(&reading.header),
                              .buffer = 0,
                              .first = first};
        lsm_samples_t    samples{};
        increment_t      increment{};
        ASSERT_TRUE(lsm_samples(&reading.burst, &samples));
        if (integrator_add(&it, &full, &samples, &increment) == INTEGRATOR_DONE) {
            increments.push_back(increment);
        }
        first = false;
    }
    ASSERT_EQ(increments.size(), 96 - (kSearch - 1));

    for (std::size_t i = 1; i < increments.size(); ++i) {
        EXPECT_EQ(increments[i].end_ns - increments[i].duration_ns, increments[i - 1].end_ns);
    }
    for (const increment_t &increment : increments) {
        const vec3_t v = increment.delta.velocity, a = increment.delta.angle;
        EXPECT_NEAR(std::hypot(v.x, v.y, v.z) / 2.5e-3, 9.81, 0.05) << "gravity";
        EXPECT_LT(std::hypot(a.x, a.y, a.z) / 2.5e-3, 0.02) << "it does not turn";
        EXPECT_EQ(increment.clipped, 0);
    }
}

} // namespace
