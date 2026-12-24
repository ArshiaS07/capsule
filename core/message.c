#include "message.h"

#include "pl_byteorder.h"

static void put_vec3(uint8_t *out, vec3_t v)
{
    pl_byteorder_put_f32le(&out[0], v.x);
    pl_byteorder_put_f32le(&out[4], v.y);
    pl_byteorder_put_f32le(&out[8], v.z);
}

void message_put_increment(uint8_t out[MESSAGE_INCREMENT_BYTES], const increment_t *increment)
{
    pl_byteorder_put_u64le(&out[0], increment->end_ns);
    pl_byteorder_put_u32le(&out[8], increment->duration_ns);
    pl_byteorder_put_u32le(&out[12], increment->clipped);
    put_vec3(&out[16], increment->delta.angle);
    put_vec3(&out[28], increment->delta.velocity);
    pl_byteorder_put_f32le(&out[40], increment->temperature_c);
}

void message_put_status(uint8_t out[MESSAGE_STATUS_BYTES], const status_t *status)
{
    const acq_counts_t *counts = &status->counts;

    pl_byteorder_put_u64le(&out[0], status->time_ns);
    pl_byteorder_put_u32le(&out[8], status->build);
    out[12] = MESSAGE_VERSION;
    out[13] = (uint8_t)status->start_reason;
    pl_byteorder_put_u16le(&out[14], LSM_RATE_HZ);
    pl_byteorder_put_u16le(&out[16], LSM_BURST_SAMPLES);
    pl_byteorder_put_u16le(&out[18], LSM_GYRO_RANGE_DPS);
    pl_byteorder_put_u16le(&out[20], LSM_ACCEL_RANGE_G);
    pl_byteorder_put_u16le(&out[22], counts->most_words);
    pl_byteorder_put_u32le(&out[24], counts->bursts);
    pl_byteorder_put_u32le(&out[28], counts->stops[ACQ_OVERFLOW]);
    pl_byteorder_put_u32le(&out[32], counts->stops[ACQ_FAILURE]);
    pl_byteorder_put_u32le(&out[36], counts->stops[ACQ_REFUSED]);
    pl_byteorder_put_u32le(&out[40], counts->stops[ACQ_WRONG_SETTINGS]);
    pl_byteorder_put_u32le(&out[44], counts->stops[ACQ_OUT_OF_STEP]);
    pl_byteorder_put_u32le(&out[48], status->sensor_starts);
    pl_byteorder_put_u32le(&out[52], status->not_sent);
}
