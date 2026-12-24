/**
 * @file  strapdown.h
 * @brief Rotation and change of velocity over an interval, from samples of rate and specific force.
 *
 * Both are taken as linear between two samples. A step of the length h, from the rates w0 to w1 and the
 * forces f0 to f1, then turns and pushes by
 *
 *     a = h/2 (w0 + w1)    turn = a + h^2/12 w0 x w1
 *     v = h/2 (f0 + f1)    push = v + 1/2 a x v + 1/6 a x (a x v) + h^2/12 (w0 x f1 + f0 x w1)
 *
 * The terms with h^2/12 are the coning and the sculling within the step (P. G. Savage, Strapdown
 * Inertial Navigation Integration Algorithm Design, parts 1 and 2, J. Guidance, Control, and Dynamics
 * 21, 1998). The steps are put together as rotations, which adds the coning and sculling between them.
 */
#ifndef STRAPDOWN_H
#define STRAPDOWN_H

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Components along the axes of the sensor. */
typedef struct {
    float x, y, z;
} vec3_t;

/** @brief Motion at one time. */
typedef struct {
    vec3_t rate;  /**< rad/s */
    vec3_t force; /**< Specific force, m/s^2. At rest it is +g along the axis that points up. */
} motion_t;

/** @brief Motion over an interval, in the axes of the sensor at its start. */
typedef struct {
    vec3_t angle;    /**< Rotation vector, rad. */
    vec3_t velocity; /**< Integral of the specific force, m/s. Gravity is still in it. */
} delta_t;

/**
 * @brief Integrates from the first sample to the last one.
 *
 * Made for intervals that turn by up to 0.05 rad, such as 2.5 ms at 1000 deg/s: there the series are
 * cut off at 3e-7 of the result.
 *
 * @param samples   steps + 1 samples. The last one is the first one of the next interval.
 * @param period_s  Time from one sample to the next.
 */
delta_t strapdown_integrate(const motion_t *samples, int steps, float period_s);

#ifdef __cplusplus
}
#endif

#endif /* STRAPDOWN_H */
