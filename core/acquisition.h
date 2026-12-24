/**
 * @file  acquisition.h
 * @brief Decides when the sensor is read and where the data goes.
 *
 * It is told what has happened and answers what to do next. It touches no bus, no pin and no clock:
 * the firmware does, in its interrupts. So every order of events can be tested on a PC.
 *
 * One burst takes two transfers: the header, then the burst itself into a free buffer. While no buffer
 * is free, the data stays in the queue of the sensor, which holds 40 ms.
 *
 * Every fault ends the same way: its cause is counted, reading stops, acq_watch() returns false and
 * the main loop starts the sensor again. It starts like this after power-up, too. So there is no other
 * way that runs only when something is broken, and nothing has to be known about the state in which
 * a fault has left the sensor.
 *
 * One context at a time: the interrupts that call these functions have the same priority, and the main
 * loop masks them for its calls.
 */
#ifndef ACQUISITION_H
#define ACQUISITION_H

#include "lsm6dsv16x.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { ACQ_BUFFERS = 2 };

/** @brief What the firmware does next. */
typedef enum {
    ACQ_WAIT,        /**< Nothing, until the next event. */
    ACQ_READ_HEADER, /**< Read a header, then call acq_header_read(). */
    ACQ_READ_BURST,  /**< Read a burst into the buffer acq->filling, then call acq_burst_read(). */
} acq_action_t;

/** @brief Why data was lost. */
typedef enum {
    ACQ_OVERFLOW,       /**< The queue was full: the main loop was too slow. */
    ACQ_FAILURE,        /**< A transfer failed. */
    ACQ_REFUSED,        /**< The contents of a burst made no sense. */
    ACQ_WRONG_SETTINGS, /**< The sensor did not have its settings. */
    ACQ_OUT_OF_STEP,    /**< The samples did not come at their times. */
    ACQ_CAUSES,         /**< How many there are. */
} acq_cause_t;

/** @brief Counts since the start of the chip. */
typedef struct {
    uint32_t bursts;
    uint32_t stops[ACQ_CAUSES];
    uint16_t most_words; /**< Highest level of the queue since acq_take_counts(). 16 is normal. */
} acq_counts_t;

/** @brief A full buffer. */
typedef struct {
    uint64_t     read_ns; /**< Just after the header was read. */
    lsm_status_t status;  /**< From the header. */
    uint8_t      buffer;  /**< 0 to ACQ_BUFFERS - 1. */
    bool         first;   /**< Since the sensor has started: it does not continue the one before. */
} acq_full_t;

/** @brief State. Set to {0}, it is stopped. All fields except @ref filling are private. */
typedef struct {
    enum { ACQ_STOPPED, ACQ_IDLE, ACQ_HEADER_RUNS, ACQ_BURST_WAITS, ACQ_BURST_RUNS } state;
    uint8_t      filling;    /**< Buffer for the next burst. */
    uint8_t      full;       /* buffers that wait for the main loop */
    bool         first;      /* no buffer was full since the start */
    uint64_t     heard_ns;   /* time of the last header */
    uint64_t     follows_ns; /* from this time on the sensor follows the reference */
    acq_full_t   info[ACQ_BUFFERS];
    acq_counts_t counts;
} acq_t;

/** @brief The sensor was set up. Its data of the first 200 ms are read, but not handed out. */
void acq_start(acq_t *acq, uint64_t now_ns);

/** @brief Something went wrong. Only the first cause counts, until the next acq_start(). */
void acq_stop(acq_t *acq, acq_cause_t why);

/**
 * @brief Stops the reading if the sensor has said nothing for 100 ms.
 *
 * @return false if it is stopped, for this or another reason, so that the sensor has to be started.
 */
bool acq_watch(acq_t *acq, uint64_t now_ns);

/**
 * @brief Tells what to do now. Called after every event: when the pin rises, when a transfer has ended,
 *        when the main loop has given a buffer back.
 *
 * @param ready  Level of the pin: a burst is waiting in the queue.
 */
acq_action_t acq_next(acq_t *acq, bool ready);

/** @name The transfer of acq_next() has ended well. If it has not, acq_stop() is called instead. */
/** @{ */
void acq_header_read(acq_t *acq, const lsm_status_t *status, uint64_t read_ns);
void acq_burst_read(acq_t *acq);
/** @} */

/** @name For the main loop */
/** @{ */

/** @brief The oldest full buffer, or NULL. Nobody writes to it until acq_release(). */
const acq_full_t *acq_full(const acq_t *acq);

/** @brief Gives the buffer of acq_full() back. */
void acq_release(acq_t *acq, uint64_t now_ns);

acq_counts_t acq_take_counts(acq_t *acq);
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* ACQUISITION_H */
