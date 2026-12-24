#include "lsm6dsv16x.h"

#include "pl_byteorder.h"

#include <stdlib.h>
#include <string.h>

/* A transfer fills them byte by byte. */
_Static_assert(sizeof(lsm_header_t) == 28, "registers 06h to 21h");
_Static_assert(sizeof(lsm_word_t) == 7, "a tag and three values");
_Static_assert(sizeof(lsm_burst_t) == LSM_BURST_WORDS * sizeof(lsm_word_t), "words without gaps");

#define AT(address) ((address) - LSM_HEADER) /* place of a register in the settings */

/* CTRL1 for the accelerometer and CTRL2 for the gyroscope: the mode that follows the reference, and 3200
 * samples a second (DS 9.14 and 9.15, AN table 15). Without the rate the sensor is off. */
enum { CTRL1 = 0x10, CTRL2 = 0x11, FOLLOW = 0x30, RATE = 0x0B };

/* The mode of the queue: the newest word replaces the oldest (DS 9.8). With 0 the queue is off. */
enum { FIFO_CTRL4 = 0x0A, CONTINUOUS = 0x06 };

/* DS 9.4 to 9.23. Registers that are not named here are 0, as after a reset. */
const uint8_t LSM_SETTINGS[LSM_SETTINGS_COUNT] = {
    [AT(0x06)] = LSM_REFERENCE_SAMPLES / 2, /* ODR_TRIG_CFG */
    [AT(0x07)] = LSM_BURST_WORDS,           /* FIFO_CTRL1: INT1 rises when one burst is waiting */
    [AT(0x09)] = 0xBB, /* FIFO_CTRL3: every sample of both sensors goes into the queue */
    [AT(FIFO_CTRL4)] = CONTINUOUS,
    [AT(0x0D)] = 0x08, /* INT1_CTRL: level of the queue */
    [AT(0x0F)] = 0x70, /* WHO_AM_I, read only */
    [AT(CTRL1)] = FOLLOW | RATE,
    [AT(CTRL2)] = FOLLOW | RATE,
    [AT(0x12)] = 0x44, /* CTRL3: as after a reset, the address counts up in a transfer */
    [AT(0x13)] = 0x01, /* CTRL4: the rising edges of the reference count */
    [AT(0x15)] = 0x03, /* CTRL6: 1000 deg/s */
    [AT(0x17)] = 0x02, /* CTRL8: 8 g */
};

const uint8_t LSM_RESET[2] = {0x01, 0x04}; /* FUNC_CFG_ACCESS: SW_POR (DS 9.1) */

/* IF_CFG: no I2C and I3C, and pull-ups at the pins for other sensors, since nothing is connected there
 * (DS 9.3). */
const uint8_t LSM_PINS[2] = {0x03, 0x41};

/* The first sample of the accelerometer comes 0.64 ms after this, and has no partner: the gyroscope
 * begins one sample later. So the queue has to wait until both run (docs/hardware.md). */
const uint8_t LSM_SWITCH_ON[3] = {CTRL1, FOLLOW | RATE, FOLLOW | RATE};
const uint8_t LSM_OPEN_QUEUE[2] = {FIFO_CTRL4, CONTINUOUS};

void lsm_prepare(uint8_t out[1 + LSM_SETTINGS_COUNT])
{
    out[0] = LSM_HEADER;
    memcpy(&out[1], LSM_SETTINGS, sizeof LSM_SETTINGS);
    out[1 + AT(FIFO_CTRL4)] = 0;
    out[1 + AT(CTRL1)] = FOLLOW;
    out[1 + AT(CTRL2)] = FOLLOW;
}

enum { TAG_GYRO = 0x01, TAG_ACCEL = 0x02 }; /* DS table 218 */

/* DS table 3: steps of 35 mdeg/s and 0.244 mg. The accelerometer reaches the end of its 16 bits just
 * before the end of its range. The gyroscope could go on to 1147 deg/s, but is specified up to 1000. */
#define GYRO_STEP  (35e-3f * 0.017453293f) /* rad/s */
#define ACCEL_STEP (0.244e-3f * 9.80665f)  /* m/s^2 */
enum { GYRO_END = LSM_GYRO_RANGE_DPS * 1000 / 35, ACCEL_END = INT16_MAX };

lsm_status_t lsm_status(const lsm_header_t *header)
{
    const uint8_t *fifo = header->fifo_status;
    const int16_t  steps = pl_byteorder_get_i16le(header->temperature);

    return (lsm_status_t){
        .words = (uint16_t)(fifo[0] | (fifo[1] & 1u) << 8), /* DIFF_FIFO (DS 9.25) */
        .overflowed = (fifo[1] & 0x08u) != 0,               /* FIFO_OVR_LATCHED (DS 9.26) */
        .settings_kept = memcmp(header->settings, LSM_SETTINGS, sizeof LSM_SETTINGS) == 0,
        .temperature_c = 25.0f + (float)steps / 256.0f, /* DS table 6 */
    };
}

/** Reads one word. Returns false if it is not from this sensor or has another count. */
static bool read_word(const lsm_word_t *word, uint8_t sensor, uint8_t count, int16_t xyz[3])
{
    xyz[0] = pl_byteorder_get_i16le(word->x);
    xyz[1] = pl_byteorder_get_i16le(word->y);
    xyz[2] = pl_byteorder_get_i16le(word->z);
    return word->tag >> 1 == (sensor << 2 | count); /* bit 0 is not documented (DS 9.84) */
}

bool lsm_samples(const lsm_burst_t *burst, lsm_samples_t *out)
{
    bool valid = true;

    out->first_count = burst->samples[0].gyro.tag >> 1 & 3u;
    for (int i = 0; i < LSM_BURST_SAMPLES; ++i) {
        const uint8_t count = (uint8_t)((out->first_count + i) & 3);
        lsm_sample_t *sample = &out->samples[i];

        valid = read_word(&burst->samples[i].gyro, TAG_GYRO, count, sample->gyro) && valid;
        valid = read_word(&burst->samples[i].accel, TAG_ACCEL, count, sample->accel) && valid;
    }
    return valid;
}

static vec3_t scaled(const int16_t xyz[3], float step)
{
    return (vec3_t){step * (float)xyz[0], step * (float)xyz[1], step * (float)xyz[2]};
}

motion_t lsm_motion(const lsm_sample_t *sample)
{
    return (motion_t){
        .rate = scaled(sample->gyro, GYRO_STEP),
        .force = scaled(sample->accel, ACCEL_STEP),
    };
}

uint8_t lsm_clipped(const lsm_sample_t *sample)
{
    unsigned bits = 0;

    for (int axis = 0; axis < 3; ++axis) {
        bits |= (unsigned)(abs(sample->gyro[axis]) >= GYRO_END) << axis;
        bits |= (unsigned)(abs(sample->accel[axis]) >= ACCEL_END) << (3 + axis);
    }
    return (uint8_t)bits;
}
