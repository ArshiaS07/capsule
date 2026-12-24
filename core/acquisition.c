#include "acquisition.h"

#include <stddef.h>

enum {
    /* The sensor follows after four periods of the reference (AN5763 rev 4, 3.3), and its first edge
     * comes within one more. */
    FOLLOWS_AFTER_NS = 5 * LSM_REFERENCE_MS * 1000000,

    /* 40 bursts, and more than the queue holds. */
    SILENCE_NS = 100 * 1000000,
};

void acq_start(acq_t *acq, uint64_t now_ns)
{
    *acq = (acq_t){
        .state = ACQ_IDLE,
        .first = true,
        .heard_ns = now_ns,
        .follows_ns = now_ns + FOLLOWS_AFTER_NS,
        .counts = acq->counts,
    };
}

void acq_stop(acq_t *acq, acq_cause_t why)
{
    if (acq->state != ACQ_STOPPED) {
        acq->state = ACQ_STOPPED;
        ++acq->counts.stops[why];
    }
}

bool acq_watch(acq_t *acq, uint64_t now_ns)
{
    const bool asked = acq->full < ACQ_BUFFERS; /* without a free buffer nobody asks the sensor */

    if (asked && now_ns >= acq->heard_ns + SILENCE_NS) {
        acq->state = ACQ_STOPPED;
    }
    return acq->state != ACQ_STOPPED;
}

acq_action_t acq_next(acq_t *acq, bool ready)
{
    if (acq->state == ACQ_BURST_WAITS) {
        acq->state = ACQ_BURST_RUNS;
        return ACQ_READ_BURST;
    }
    if (acq->state == ACQ_IDLE && ready && acq->full < ACQ_BUFFERS) {
        acq->state = ACQ_HEADER_RUNS;
        return ACQ_READ_HEADER;
    }
    return ACQ_WAIT;
}

void acq_header_read(acq_t *acq, const lsm_status_t *status, uint64_t read_ns)
{
    if (acq->state != ACQ_HEADER_RUNS) {
        return; /* the main loop has stopped it meanwhile */
    }
    if (!status->settings_kept) {
        acq_stop(acq, ACQ_WRONG_SETTINGS);
        return;
    }
    if (status->words > acq->counts.most_words) {
        acq->counts.most_words = status->words;
    }
    if (status->overflowed) {
        acq_stop(acq, ACQ_OVERFLOW);
        return;
    }
    acq->heard_ns = read_ns;
    if (status->words < LSM_BURST_WORDS) {
        acq->state = ACQ_IDLE; /* the pin was still high from the burst before */
        return;
    }
    acq->info[acq->filling] = (acq_full_t){
        .read_ns = read_ns,
        .status = *status,
        .buffer = acq->filling,
        .first = acq->first,
    };
    acq->state = ACQ_BURST_WAITS;
}

void acq_burst_read(acq_t *acq)
{
    if (acq->state != ACQ_BURST_RUNS) {
        return;
    }
    acq->state = ACQ_IDLE;
    ++acq->counts.bursts;
    if (acq->info[acq->filling].read_ns < acq->follows_ns) {
        return; /* the same buffer is filled again */
    }
    acq->first = false;
    acq->filling = (uint8_t)((acq->filling + 1) % ACQ_BUFFERS);
    ++acq->full;
}

const acq_full_t *acq_full(const acq_t *acq)
{
    if (acq->state == ACQ_STOPPED || acq->full == 0) {
        return NULL;
    }
    return &acq->info[(acq->filling + ACQ_BUFFERS - acq->full) % ACQ_BUFFERS];
}

void acq_release(acq_t *acq, uint64_t now_ns)
{
    if (acq->full == ACQ_BUFFERS) {
        acq->heard_ns = now_ns; /* there was no free buffer, so the silence was not the sensor's */
    }
    --acq->full;
}

acq_counts_t acq_take_counts(acq_t *acq)
{
    const acq_counts_t counts = acq->counts;

    acq->counts.most_words = 0;
    return counts;
}
