/**
 * @file  sample_clock.h
 * @brief When each sample was taken, on the clock of the chip.
 *
 * The sensor follows a reference that is made from this clock (AN5763 rev 4, 3.3). So its samples are
 * one period apart, on average exactly and each of them within 23 us (docs/hardware.md), and only the
 * time of the first one has to be found. No sample is in the queue before it was taken: every reading
 * of the queue gives an upper limit for that time, and the lowest one of the first readings is kept.
 * From then on every reading is a check.
 */
#ifndef SAMPLE_CLOCK_H
#define SAMPLE_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief State, private. Set to {0}, it begins to search. */
typedef struct {
    uint64_t first_ns; /* time of sample 0 */
    int      readings; /* from which it was found */
} sample_clock_t;

/** @brief The times are known. This takes 16 readings, 40 ms. */
bool sample_clock_found(const sample_clock_t *clock);

/**
 * @brief Tells that @p newest was the newest sample in the queue, just before @p read_ns.
 *
 * @return false if this does not fit the times that were found: samples are missing, or the sensor
 *         does not follow the reference.
 */
bool sample_clock_observe(sample_clock_t *clock, uint64_t newest, uint64_t read_ns);

/** @brief Time of a sample. Only valid if the times are known. */
uint64_t sample_clock_time(const sample_clock_t *clock, uint64_t sample);

#ifdef __cplusplus
}
#endif

#endif /* SAMPLE_CLOCK_H */
