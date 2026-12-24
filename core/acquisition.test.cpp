#include "acquisition.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <functional>

using testing::Each;

namespace
{

constexpr std::uint64_t kMs = 1'000'000; // ns
constexpr std::uint64_t kStart = 5'000 * kMs;
constexpr std::uint64_t kFollows = kStart + 200 * kMs;

/// A good header, with this many words in the queue.
constexpr lsm_status_t status(int words)
{
    return {.words = static_cast<std::uint16_t>(words),
            .overflowed = false,
            .settings_kept = true,
            .temperature_c = 25};
}

constexpr lsm_status_t kGood = status(LSM_BURST_WORDS);

acq_t started()
{
    acq_t acq{};
    acq_start(&acq, kStart);
    return acq;
}

void read_header(acq_t &acq, const lsm_status_t &status, std::uint64_t read_ns)
{
    ASSERT_EQ(acq_next(&acq, true), ACQ_READ_HEADER);
    acq_header_read(&acq, &status, read_ns);
}

/// What the interrupts do when a burst is waiting.
void read_burst(acq_t &acq, std::uint64_t read_ns, const lsm_status_t &status = kGood)
{
    read_header(acq, status, read_ns);
    ASSERT_EQ(acq_next(&acq, true), ACQ_READ_BURST);
    acq_burst_read(&acq);
}

TEST(Acquisition, IsStoppedUntilTheSensorHasStarted)
{
    acq_t acq{};
    EXPECT_FALSE(acq_watch(&acq, 0));
    EXPECT_EQ(acq_next(&acq, true), ACQ_WAIT);
    EXPECT_EQ(acq_full(&acq), nullptr);

    acq_start(&acq, kStart);
    EXPECT_TRUE(acq_watch(&acq, kStart));
    EXPECT_EQ(acq_next(&acq, true), ACQ_READ_HEADER);
}

TEST(Acquisition, ReadsTheHeaderThenTheBurstAndOnlyOneAtATime)
{
    acq_t acq = started();
    EXPECT_EQ(acq_next(&acq, false), ACQ_WAIT);
    EXPECT_EQ(acq_next(&acq, true), ACQ_READ_HEADER);
    EXPECT_EQ(acq_next(&acq, true), ACQ_WAIT) << "the header is being read";
    acq_header_read(&acq, &kGood, kFollows);
    EXPECT_EQ(acq_next(&acq, false), ACQ_READ_BURST);
    EXPECT_EQ(acq_next(&acq, true), ACQ_WAIT) << "the burst is being read";
    EXPECT_EQ(acq_full(&acq), nullptr);
    acq_burst_read(&acq);
    EXPECT_NE(acq_full(&acq), nullptr);
    EXPECT_EQ(acq_next(&acq, false), ACQ_WAIT);
    EXPECT_EQ(acq_next(&acq, true), ACQ_READ_HEADER);
}

TEST(Acquisition, HandsTheBurstsOutInOrder)
{
    acq_t acq = started();
    read_burst(acq, kFollows);
    for (int i = 0; i < 5; ++i) {
        const std::uint64_t now = kFollows + static_cast<std::uint64_t>(i) + 1;
        read_burst(acq, now, status(17 + i));

        const acq_full_t *older = acq_full(&acq);
        ASSERT_NE(older, nullptr);
        EXPECT_EQ(older->read_ns, now - 1);
        EXPECT_EQ(older->status.words, 16 + i);
        EXPECT_EQ(older->buffer, i % ACQ_BUFFERS);
        EXPECT_EQ(older->first, i == 0);
        acq_release(&acq, now);
    }
    acq_release(&acq, kFollows + 6);
    EXPECT_EQ(acq_full(&acq), nullptr);
    EXPECT_EQ(acq_take_counts(&acq).bursts, 6);
}

TEST(Acquisition, ReadsNothingWithoutAFreeBuffer)
{
    acq_t acq = started();
    read_burst(acq, kFollows);
    read_burst(acq, kFollows + 1);
    EXPECT_EQ(acq_next(&acq, true), ACQ_WAIT);

    const std::uint8_t free = acq_full(&acq)->buffer;
    acq_release(&acq, kFollows + 2);
    EXPECT_EQ(acq_next(&acq, true), ACQ_READ_HEADER);
    EXPECT_EQ(acq.filling, free);
    EXPECT_NE(acq.filling, acq_full(&acq)->buffer);
}

/// Until then the sensor does not follow the reference, and its times would be wrong.
TEST(Acquisition, KeepsTheFirst200MillisecondsToItself)
{
    acq_t acq = started();
    for (std::uint64_t at = kStart + 3 * kMs; at < kFollows; at += 3 * kMs) {
        read_burst(acq, at);
        ASSERT_EQ(acq_full(&acq), nullptr) << at;
        ASSERT_TRUE(acq_watch(&acq, at));
    }
    read_burst(acq, kFollows - 1);
    EXPECT_EQ(acq_full(&acq), nullptr);
    read_burst(acq, kFollows);
    ASSERT_NE(acq_full(&acq), nullptr);
    EXPECT_TRUE(acq_full(&acq)->first);
}

/// The pin falls a moment after the queue was read.
TEST(Acquisition, WaitsOnIfThereIsLessThanABurst)
{
    acq_t acq = started();
    for (const int words : {0, 1, 15}) {
        read_header(acq, status(words), kFollows);
        EXPECT_EQ(acq_next(&acq, false), ACQ_WAIT);
    }
    EXPECT_TRUE(acq_watch(&acq, kFollows));
    read_burst(acq, kFollows);
    EXPECT_NE(acq_full(&acq), nullptr);
}

struct Fault {
    const char                  *name;
    std::function<void(acq_t &)> happen;
    acq_cause_t                  cause;
};

constexpr lsm_status_t kFull{
    .words = 256, .overflowed = true, .settings_kept = true, .temperature_c = 25};
constexpr lsm_status_t kNonsense{
    .words = 511, .overflowed = true, .settings_kept = false, .temperature_c = 25};

const Fault kFaults[] = {
    {"the queue was full", [](acq_t &acq) { read_header(acq, kFull, kFollows); }, ACQ_OVERFLOW},
    {"the settings are lost, and the rest of the header is as wrong",
     [](acq_t &acq) { read_header(acq, kNonsense, kFollows); }, ACQ_WRONG_SETTINGS},
    {"the header could not be read",
     [](acq_t &acq) {
         ASSERT_EQ(acq_next(&acq, true), ACQ_READ_HEADER);
         acq_stop(&acq, ACQ_FAILURE);
     },
     ACQ_FAILURE},
    {"the burst could not be read",
     [](acq_t &acq) {
         read_header(acq, kGood, kFollows);
         ASSERT_EQ(acq_next(&acq, true), ACQ_READ_BURST);
         acq_stop(&acq, ACQ_FAILURE);
     },
     ACQ_FAILURE},
    {"the burst makes no sense", [](acq_t &acq) { acq_stop(&acq, ACQ_REFUSED); }, ACQ_REFUSED},
    {"the times do not fit", [](acq_t &acq) { acq_stop(&acq, ACQ_OUT_OF_STEP); }, ACQ_OUT_OF_STEP},
};

TEST(Acquisition, StopsAfterEveryFaultAndCanStartAgain)
{
    for (const Fault &fault : kFaults) {
        SCOPED_TRACE(fault.name);
        acq_t acq = started();
        read_burst(acq, kFollows);
        fault.happen(acq);

        EXPECT_FALSE(acq_watch(&acq, kFollows + 1));
        EXPECT_EQ(acq_next(&acq, true), ACQ_WAIT);
        EXPECT_EQ(acq_full(&acq), nullptr) << "what was read before is not handed out any more";
        EXPECT_LE(acq.counts.most_words, 256) << "a header without the settings tells nothing";
        for (int cause = 0; cause < ACQ_CAUSES; ++cause) {
            EXPECT_EQ(acq.counts.stops[cause], cause == fault.cause) << cause;
        }

        acq_start(&acq, kFollows);
        EXPECT_TRUE(acq_watch(&acq, kFollows));
        read_burst(acq, kFollows + 200 * kMs);
        ASSERT_NE(acq_full(&acq), nullptr);
        EXPECT_TRUE(acq_full(&acq)->first);
        EXPECT_EQ(acq.counts.stops[fault.cause], 1) << "the counts are kept";
        EXPECT_EQ(acq.counts.bursts, 2);
    }
}

TEST(Acquisition, CountsOnlyTheFirstCause)
{
    acq_t acq = started();
    acq_stop(&acq, ACQ_REFUSED);
    acq_stop(&acq, ACQ_REFUSED);
    acq_stop(&acq, ACQ_FAILURE);
    EXPECT_EQ(acq.counts.stops[ACQ_REFUSED], 1);
    EXPECT_EQ(acq.counts.stops[ACQ_FAILURE], 0);
}

/// The main loop can stop it while a transfer is still running.
TEST(Acquisition, IgnoresATransferThatEndsAfterTheStop)
{
    acq_t in_header = started();
    acq_next(&in_header, true);
    acq_t in_burst = in_header;
    acq_header_read(&in_burst, &kGood, kFollows);
    acq_next(&in_burst, true);

    acq_stop(&in_header, ACQ_REFUSED);
    acq_header_read(&in_header, &kGood, kFollows);
    EXPECT_EQ(acq_next(&in_header, true), ACQ_WAIT);

    acq_stop(&in_burst, ACQ_REFUSED);
    acq_burst_read(&in_burst);
    EXPECT_EQ(acq_next(&in_burst, true), ACQ_WAIT);
    EXPECT_EQ(in_burst.counts.bursts, 0);
}

TEST(Acquisition, StopsWhenTheSensorIsSilent)
{
    acq_t acq = started();
    EXPECT_TRUE(acq_watch(&acq, kStart + 100 * kMs - 1));
    EXPECT_FALSE(acq_watch(&acq, kStart + 100 * kMs));

    acq = started();
    read_burst(acq, kFollows); // into one of the two buffers
    EXPECT_TRUE(acq_watch(&acq, kFollows - 10 * kMs)) << "a time from just before an interrupt";
    EXPECT_TRUE(acq_watch(&acq, kFollows + 100 * kMs - 1));
    EXPECT_FALSE(acq_watch(&acq, kFollows + 100 * kMs));
    EXPECT_EQ(acq_next(&acq, true), ACQ_WAIT) << "nothing is read while the sensor is started";
    EXPECT_THAT(acq.counts.stops, Each(0));
}

/// If the main loop is late, nobody has asked the sensor. If the queue was full, the header will tell.
TEST(Acquisition, DoesNotTakeALateMainLoopForSilence)
{
    acq_t acq = started();
    read_burst(acq, kFollows);
    read_burst(acq, kFollows + 1);
    EXPECT_TRUE(acq_watch(&acq, kFollows + 150 * kMs));
    acq_release(&acq, kFollows + 150 * kMs);
    EXPECT_TRUE(acq_watch(&acq, kFollows + 150 * kMs));

    acq_release(&acq, kFollows + 240 * kMs);
    EXPECT_FALSE(acq_watch(&acq, kFollows + 250 * kMs)) << "a buffer was free all this time";
}

TEST(Acquisition, KnowsHowFullTheQueueWas)
{
    acq_t acq = started();
    for (const int words : {18, 44, 20}) {
        read_burst(acq, kStart, status(words));
    }
    const acq_counts_t counts = acq_take_counts(&acq);
    EXPECT_EQ(counts.most_words, 44);
    EXPECT_EQ(counts.bursts, 3);
    EXPECT_THAT(counts.stops, Each(0));
    EXPECT_EQ(acq_take_counts(&acq).most_words, 0) << "it begins again";
    EXPECT_EQ(acq_take_counts(&acq).bursts, 3) << "these go on";
}

} // namespace
