#include "sample_clock.h"

#include "lsm6dsv16x.h"
#include "readings.test.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>

namespace
{

constexpr std::uint64_t kSearch = 16;             // readings
constexpr std::uint64_t kFirst = 734'000'123'456; // ns, time of sample 0

/// When sample n was taken.
constexpr std::uint64_t taken(std::uint64_t n)
{
    return kFirst + n * LSM_PERIOD_NS;
}

/// The newest sample at reading i. Each reading takes eight out of the queue.
constexpr std::uint64_t newest(std::uint64_t i)
{
    return 8 * i + 7;
}

/// A clock that has found the times, from readings without a delay.
sample_clock_t found_clock()
{
    sample_clock_t clock{};
    for (std::uint64_t i = 0; i < kSearch; ++i) {
        sample_clock_observe(&clock, newest(i), taken(newest(i)));
    }
    return clock;
}

TEST(SampleClock, FindsTheTimesWithSixteenReadings)
{
    sample_clock_t clock{};
    for (std::uint64_t i = 0; i < kSearch; ++i) {
        EXPECT_FALSE(sample_clock_found(&clock));
        EXPECT_TRUE(sample_clock_observe(&clock, newest(i), taken(newest(i))));
    }
    EXPECT_TRUE(sample_clock_found(&clock));
    EXPECT_EQ(sample_clock_time(&clock, 0), taken(0));
    EXPECT_EQ(sample_clock_time(&clock, 1000), taken(1000));
}

/// Whichever reading had the smallest delay.
TEST(SampleClock, KeepsTheLowestLimit)
{
    for (std::uint64_t best = 0; best < kSearch; ++best) {
        sample_clock_t clock{};
        for (std::uint64_t i = 0; i < kSearch; ++i) {
            const std::uint64_t delay = 40'000 + (i == best ? 0 : 1'000 * (1 + i % 3));
            sample_clock_observe(&clock, newest(i), taken(newest(i)) + delay);
        }
        EXPECT_EQ(sample_clock_time(&clock, 0), taken(0) + 40'000) << "reading " << best;
    }
}

TEST(SampleClock, DoesNotMoveAfterThat)
{
    sample_clock_t clock = found_clock();
    EXPECT_TRUE(sample_clock_observe(&clock, 200, taken(200) - 20'000));
    EXPECT_TRUE(sample_clock_observe(&clock, 208, taken(208) + 100'000));
    EXPECT_EQ(sample_clock_time(&clock, 0), taken(0));
}

/// The newest sample can be one period old, and an interrupt can be late.
TEST(SampleClock, AcceptsALateReading)
{
    sample_clock_t clock = found_clock();
    EXPECT_TRUE(sample_clock_observe(&clock, 200, taken(201)));
    EXPECT_TRUE(sample_clock_observe(&clock, 200, taken(202)));
}

/// The sensor counts its samples from 0 to 3, so four of them can go missing without a trace there.
TEST(SampleClock, NoticesFourMissingSamples)
{
    sample_clock_t clock = found_clock();
    EXPECT_FALSE(sample_clock_observe(&clock, 200, taken(204)));
    EXPECT_FALSE(sample_clock_observe(&clock, 200, taken(200) + (1ULL << 32))) << "or many";
}

TEST(SampleClock, NoticesFourSamplesThatWentMissingDuringTheSearch)
{
    sample_clock_t clock{};
    for (std::uint64_t i = 0; i < kSearch; ++i) {
        sample_clock_observe(&clock, newest(i), taken(newest(i) + (i < 5 ? 0 : 4)));
    }
    EXPECT_FALSE(sample_clock_observe(&clock, newest(kSearch), taken(newest(kSearch) + 4)));
}

/// Without the reference a sensor runs by its own oscillator, a little too fast or too slow.
TEST(SampleClock, NoticesASensorThatRunsAlone)
{
    for (const std::uint64_t own_period :
         {LSM_PERIOD_NS * 99ULL / 100, LSM_PERIOD_NS * 101ULL / 100}) {
        sample_clock_t clock = found_clock();
        std::uint64_t  n = newest(kSearch - 1);
        const auto     begin = n;
        do {
            n += 8;
        } while (n < LSM_RATE_HZ &&
                 sample_clock_observe(&clock, n, taken(begin) + (n - begin) * own_period));
        EXPECT_LT(n, LSM_RATE_HZ) << own_period;
    }
}

TEST(SampleClock, IsStillExactAfterAMonth)
{
    constexpr std::uint64_t kMonth = 30ULL * 24 * 3600; // s
    const sample_clock_t    clock = found_clock();
    EXPECT_EQ(sample_clock_time(&clock, kMonth * LSM_RATE_HZ), kFirst + kMonth * 1'000'000'000);
}

/// Wherever in the beat it begins, it finds the same time within 3 us.
TEST(SampleClock, FitsTheRealSensor)
{
    const std::vector<Reading> readings = sensor_at_rest();
    std::uint64_t              earliest = UINT64_MAX, latest = 0;
    for (std::size_t begin = 0; begin < 2 * kSearch; ++begin) {
        sample_clock_t clock{};
        for (std::size_t i = begin; i < readings.size(); ++i) {
            // The recording begins at 0. A second is added, since sample 0 was taken before that.
            const std::uint64_t read_ns = readings[i].read_ns + 1'000'000'000;
            ASSERT_TRUE(sample_clock_observe(&clock, newest(i), read_ns)) << begin << ", " << i;
        }
        ASSERT_TRUE(sample_clock_found(&clock));
        earliest = std::min(earliest, sample_clock_time(&clock, 0));
        latest = std::max(latest, sample_clock_time(&clock, 0));
    }
    EXPECT_LT(latest - earliest, 3'000);
}

} // namespace
