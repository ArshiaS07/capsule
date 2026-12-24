/**
 * @file  message.h
 * @brief The two messages of the capsule as bytes. docs/protocol.md describes them.
 *
 * They are the payloads of the frames that pl-link makes.
 */
#ifndef MESSAGE_H
#define MESSAGE_H

#include "acquisition.h"
#include "integrator.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    MESSAGE_VERSION = 1, /**< Raised by every change of a message. */

    MESSAGE_STATUS = 0x01, /**< Ids. */
    MESSAGE_INCREMENT = 0x10,

    MESSAGE_STATUS_BYTES = 56,
    MESSAGE_INCREMENT_BYTES = 44,
};

/** @brief Why the chip has started. */
typedef enum {
    START_POWER = 1,
    START_BUTTON = 2,
    START_WATCHDOG = 3,
    START_FAULT = 4,
    START_SOFTWARE = 5,
} start_reason_t;

/** @brief How the device is doing. */
typedef struct {
    uint64_t       time_ns; /**< Of this report, since the start of the chip. */
    uint32_t       build; /**< First 8 digits of the firmware's commit, 0 if a file was changed. */
    start_reason_t start_reason;
    acq_counts_t   counts;
    uint32_t       sensor_starts;
    uint32_t       not_sent; /**< Frames that the PC did not take. */
} status_t;

void message_put_increment(uint8_t out[MESSAGE_INCREMENT_BYTES], const increment_t *increment);
void message_put_status(uint8_t out[MESSAGE_STATUS_BYTES], const status_t *status);

#ifdef __cplusplus
}
#endif

#endif /* MESSAGE_H */
