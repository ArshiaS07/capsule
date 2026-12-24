#include "strapdown.h"

static vec3_t add(vec3_t a, vec3_t b)
{
    return (vec3_t){a.x + b.x, a.y + b.y, a.z + b.z};
}

static vec3_t subtract(vec3_t a, vec3_t b)
{
    return (vec3_t){a.x - b.x, a.y - b.y, a.z - b.z};
}

static vec3_t scale(float s, vec3_t a)
{
    return (vec3_t){s * a.x, s * a.y, s * a.z};
}

static vec3_t cross(vec3_t a, vec3_t b)
{
    return (vec3_t){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static float dot(vec3_t a, vec3_t b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

/** Turns v by the rotation vector r. The rest of the series begins with |r|^4 / 24. */
static vec3_t rotate(vec3_t r, vec3_t v)
{
    const vec3_t once = cross(r, v);

    return add(v, add(scale(1.0f - dot(r, r) / 6.0f, once), scale(0.5f, cross(r, once))));
}

/** The rotation a and then b (Baker, Campbell, Hausdorff). The rest begins with |a|^2 |b|^2 / 24. */
static vec3_t compose(vec3_t a, vec3_t b)
{
    const vec3_t once = cross(a, b);

    return add(add(a, b), add(scale(0.5f, once), scale(1.0f / 12.0f, cross(subtract(a, b), once))));
}

delta_t strapdown_integrate(const motion_t *samples, int steps, float period_s)
{
    const float h_2 = period_s / 2.0f;
    const float h2_12 = period_s * period_s / 12.0f;
    delta_t     sum = {0};

    for (int i = 0; i < steps; ++i) {
        const vec3_t w0 = samples[i].rate, w1 = samples[i + 1].rate;
        const vec3_t f0 = samples[i].force, f1 = samples[i + 1].force;

        const vec3_t a = scale(h_2, add(w0, w1));
        const vec3_t v = scale(h_2, add(f0, f1));
        const vec3_t coning = scale(h2_12, cross(w0, w1));
        const vec3_t sculling = scale(h2_12, add(cross(w0, f1), cross(f0, w1)));

        const vec3_t once = cross(a, v);
        const vec3_t rotation = add(scale(0.5f, once), scale(1.0f / 6.0f, cross(a, once)));

        const vec3_t turn = add(a, coning);
        const vec3_t push = add(add(v, rotation), sculling);

        sum.velocity = add(sum.velocity, rotate(sum.angle, push));
        sum.angle = compose(sum.angle, turn);
    }
    return sum;
}
