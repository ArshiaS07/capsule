#include "integrator.h"

integrator_result_t integrator_add(integrator_t *it, const acq_full_t *full,
                                   const lsm_samples_t *burst, increment_t *out)
{
    if (full->first) {
        *it = (integrator_t){.first_count = burst->first_count};
    }

    /* The queue held this burst and what came after it. */
    const uint64_t newest = it->samples + full->status.words / 2u - 1u;

    if (burst->first_count != it->first_count ||
        !sample_clock_observe(&it->clock, newest, full->read_ns)) {
        return INTEGRATOR_OUT_OF_STEP;
    }

    motion_t motion[1 + LSM_BURST_SAMPLES] = {lsm_motion(&it->last)};
    uint8_t  clipped = lsm_clipped(&it->last);

    for (int i = 0; i < LSM_BURST_SAMPLES; ++i) {
        motion[1 + i] = lsm_motion(&burst->samples[i]);
        clipped |= lsm_clipped(&burst->samples[i]);
    }
    it->last = burst->samples[LSM_BURST_SAMPLES - 1];
    it->samples += LSM_BURST_SAMPLES;

    if (!sample_clock_found(&it->clock)) {
        return INTEGRATOR_SEARCHES;
    }
    *out = (increment_t){
        .end_ns = sample_clock_time(&it->clock, it->samples - 1),
        .duration_ns = LSM_BURST_SAMPLES * LSM_PERIOD_NS,
        .clipped = clipped,
        .delta = strapdown_integrate(motion, LSM_BURST_SAMPLES, 1.0f / (float)LSM_RATE_HZ),
        .temperature_c = full->status.temperature_c,
    };
    return INTEGRATOR_DONE;
}
