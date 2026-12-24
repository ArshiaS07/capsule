#include "sample_clock.h"

#include "lsm6dsv16x.h"

enum {
    /* One period of the reference. In between, the sensor drifts away and is put right by the next
     * edge, so this finds the same time after every start. */
    SEARCH = LSM_REFERENCE_SAMPLES / LSM_BURST_SAMPLES,

    /* The newest sample is up to one period old when it is read. If four are missing, which the count
     * in the queue does not show, it seems to be four periods older. */
    LATEST_NS = 3 * LSM_PERIOD_NS,

    EARLIEST_NS = -LSM_PERIOD_NS / 2,
};

bool sample_clock_found(const sample_clock_t *clock)
{
    return clock->readings == SEARCH;
}

bool sample_clock_observe(sample_clock_t *clock, uint64_t newest, uint64_t read_ns)
{
    const int64_t late = (int64_t)(read_ns - sample_clock_time(clock, newest));

    if (sample_clock_found(clock)) {
        return EARLIEST_NS < late && late < LATEST_NS;
    }
    if (clock->readings == 0 || late < 0) {
        clock->first_ns = read_ns - newest * LSM_PERIOD_NS;
    }
    ++clock->readings;
    return true;
}

uint64_t sample_clock_time(const sample_clock_t *clock, uint64_t sample)
{
    return clock->first_ns + sample * LSM_PERIOD_NS;
}
