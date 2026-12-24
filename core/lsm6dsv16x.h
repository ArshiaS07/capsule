/**
 * @file  lsm6dsv16x.h
 * @brief The sensor LSM6DSV16X as bytes: its settings, its status and its samples.
 *
 * The only file that knows the sensor's registers. It touches no bus. "DS" is the data sheet DS13510
 * rev 4, "AN" the application note AN5763 rev 4.
 *
 * The settings lie side by side in the registers 06h to 19h, followed by the level of the queue and the
 * temperature (DS 8). One transfer reads them all: the header. It comes before every burst of samples
 * and tells whether the sensor still has its settings, how much is waiting and how warm it is.
 */
#ifndef LSM6DSV16X_H
#define LSM6DSV16X_H

#include "strapdown.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    LSM_REFERENCE_MS = 40, /**< Period of the signal that the sensor follows, on INT2 (AN 3.3). */
    LSM_REFERENCE_SAMPLES = 128, /**< Samples in one such period. */
    LSM_RATE_HZ = 1000 * LSM_REFERENCE_SAMPLES / LSM_REFERENCE_MS,
    LSM_PERIOD_NS = 1000000000 / LSM_RATE_HZ,

    LSM_RESET_MS = 30,    /**< See LSM_RESET. */
    LSM_SWITCH_ON_MS = 2, /**< See LSM_SWITCH_ON. */

    LSM_GYRO_RANGE_DPS = 1000,
    LSM_ACCEL_RANGE_G = 8,

    LSM_READ = 0x80,   /**< Added to the address of a register to read from it on (DS 5.1.3). */
    LSM_HEADER = 0x06, /**< First register of the header, ODR_TRIG_CFG. */
    LSM_SETTINGS_COUNT = 20, /**< Registers 06h to 19h. */

    LSM_QUEUE = 0x78,      /**< First register of the queue, FIFO_DATA_OUT_TAG (DS 9.84). */
    LSM_BURST_SAMPLES = 8, /**< Read at a time. They make an increment (docs/protocol.md, Rate). */
    LSM_BURST_WORDS = 2 * LSM_BURST_SAMPLES,
};

/** @brief Registers 06h to 19h of the running sensor. */
extern const uint8_t LSM_SETTINGS[LSM_SETTINGS_COUNT];

/**
 * @name Start
 * What goes over the bus to start the sensor, in this order (AN 3.3 and 5.7). Each is the address of a
 * register, its value, and the values of the registers after it. At the end the sensor has
 * LSM_SETTINGS.
 */
/** @{ */
extern const uint8_t LSM_RESET[2]; /**< As after power-up. Then it needs LSM_RESET_MS of peace. */
extern const uint8_t LSM_PINS[2];  /**< It listens to SPI only. */

/** @brief All settings, but the sensors and the queue are still off. After it the reference begins. */
void lsm_prepare(uint8_t out[1 + LSM_SETTINGS_COUNT]);

extern const uint8_t LSM_SWITCH_ON[3];  /**< Both sensors. They need LSM_SWITCH_ON_MS. */
extern const uint8_t LSM_OPEN_QUEUE[2]; /**< It begins with a word of the gyroscope then. */
/** @} */

/** @brief Header as read from the sensor, 28 bytes. */
typedef struct {
    uint8_t settings[LSM_SETTINGS_COUNT];
    uint8_t ctrl_status;    /* 1Ah */
    uint8_t fifo_status[2]; /* 1Bh, 1Ch */
    uint8_t other[3];       /* 1Dh ALL_INT_SRC, 1Eh STATUS_REG, 1Fh not documented */
    uint8_t temperature[2]; /* 20h, 21h */
} lsm_header_t;

/** @brief What a header tells. */
typedef struct {
    uint16_t words;      /**< In the queue, of 256. */
    bool     overflowed; /**< The queue was full, so samples are lost. Stays until it is emptied. */
    bool     settings_kept; /**< The registers 06h to 19h are LSM_SETTINGS. */
    float    temperature_c;
} lsm_status_t;

/** @brief Word of the queue: which sensor and which sample, and its three values, low byte first. */
typedef struct {
    uint8_t tag;
    uint8_t x[2], y[2], z[2];
} lsm_word_t;

/** @brief Burst as read from the queue. */
typedef struct {
    struct {
        lsm_word_t gyro, accel;
    } samples[LSM_BURST_SAMPLES];
} lsm_burst_t;

/** @brief Both sensors at one time, in steps of the sensor. */
typedef struct {
    int16_t gyro[3];
    int16_t accel[3];
} lsm_sample_t;

/** @brief Contents of a burst. */
typedef struct {
    lsm_sample_t samples[LSM_BURST_SAMPLES];
    /** The sensor counts its samples from 0 to 3. A burst has 8, so this count of its first one stays
     *  the same from burst to burst, until samples are lost. */
    uint8_t first_count;
} lsm_samples_t;

lsm_status_t lsm_status(const lsm_header_t *header);

/**
 * @brief Decodes a burst.
 *
 * @return false if a word is missing, out of order or of another kind. Then @p out is not valid.
 */
bool lsm_samples(const lsm_burst_t *burst, lsm_samples_t *out);

/** @brief The sample in rad/s and m/s^2. */
motion_t lsm_motion(const lsm_sample_t *sample);

/** @brief Axes at the end of their range: bits 0 to 2 gyroscope x, y, z, 3 to 5 accelerometer. */
uint8_t lsm_clipped(const lsm_sample_t *sample);

#ifdef __cplusplus
}
#endif

#endif /* LSM6DSV16X_H */
