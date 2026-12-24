/**
 * @file  sensor.h
 * @brief The motion sensor: starts it, reads it and makes increments of its samples.
 *
 * It is read in interrupts. The functions here are for the main loop.
 */
#ifndef SENSOR_H
#define SENSOR_H

#include "acquisition.h"
#include "integrator.h"

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Gives the next increment, if there is one.
 *
 * It also starts the sensor, at first and after every fault, which takes 34 ms. Samples are lost if it is
 * not called for 40 ms.
 */
bool sensor_next(increment_t *out);

/** @brief Counts since the start of the chip. The search for the highest level begins again. */
acq_counts_t sensor_take_counts(void);

/** @brief How often the sensor was started, also without success. */
uint32_t sensor_starts(void);

#endif /* SENSOR_H */
