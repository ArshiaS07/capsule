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

#endif /* CLOCK_H */
