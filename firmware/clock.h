/**
 * @file  clock.h
 * @brief The time of the capsule.
 *
 * It comes from TIM2, which counts microseconds and makes the beat for the sensor at the same time. So
 * the sensor, which follows the beat, and the time can not drift apart.
 */
#ifndef CLOCK_H
#define CLOCK_H

#include <stdint.h>

/** @brief Starts the time at 0. The timer was set up. */
void clock_start(void);

/**
 * @brief Time since clock_start(), in steps of 1 us. It never goes back, in the main loop and in every
 *        interrupt that is less urgent than the one of TIM2.
 */
uint64_t clock_now_ns(void);

/** @name The beat that the sensor follows
 *  A rising edge at A15 every LSM_REFERENCE_MS, from the start of the next period on. Without the beat
 *  the line is low. */
/** @{ */
void clock_start_beat(void);
void clock_stop_beat(void);
/** @} */

#endif /* CLOCK_H */
