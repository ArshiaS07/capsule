/**
 * @file  integrator.h
 * @brief Joins the bursts of the sensor and makes one increment of each.
 *
 * An increment goes from the last sample of the burst before to the last sample of this one. So it
 * starts exactly where the one before has ended: at the same sample, at the same nanosecond.
 *
 * After the sensor has started there is no increment until the times of its samples are known, which
 * takes 16 bursts, 40 ms.
 */
#ifndef INTEGRATOR_H
#define INTEGRATOR_H

#include "acquisition.h"
#include "lsm6dsv16x.h"
#include "sample_clock.h"
#include "strapdown.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief What happened in one interval. */
typedef struct {
    uint64_t end_ns; /**< Time of its last sample, since the start of the chip. */
    uint32_t duration_ns;
    uint8_t
        clipped; /**< See lsm_clipped(), over all its samples, the first and the last included. */
    delta_t delta;
    float   temperature_c; /**< Of the sensor. */
} increment_t;

/** @brief State, private. The first burst after a start sets it up. */
typedef struct {
    sample_clock_t clock;
    lsm_sample_t   last;        /* of the burst before */
    uint8_t        first_count; /* the same in every burst */
    uint64_t       samples;     /* in the bursts so far */
} integrator_t;

/** @brief What became of a burst. */
typedef enum {
    INTEGRATOR_SEARCHES,    /**< No increment: the times are not known yet. */
    INTEGRATOR_DONE,        /**< The increment is in @p out. */
    INTEGRATOR_OUT_OF_STEP, /**< No increment: the samples did not come at their times. Nothing that
                             *   follows can be used, so the sensor has to be started again. */
} integrator_result_t;

integrator_result_t integrator_add(integrator_t *it, const acq_full_t *full,
                                   const lsm_samples_t *burst, increment_t *out);

#ifdef __cplusplus
}
#endif

#endif /* INTEGRATOR_H */
