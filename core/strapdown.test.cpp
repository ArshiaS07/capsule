#include "strapdown.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>
#include <random>

namespace
{

// One increment of the firmware.
constexpr int    kSteps = 8;
constexpr double kPeriod = 1.0 / 3200;

// Just inside the ranges of the sensor, 1000 deg/s and 8 g.
constexpr double kRate = 17;  // rad/s
constexpr double kForce = 78; // m/s^2

constexpr double kTenHertz = 2 * std::numbers::pi * 10; // rad/s

// Rounding: single precision has 7 digits, and an interval turns by up to 0.04 rad and pushes by 0.2 m/s.
constexpr double kExactAngle = 1e-8;    // rad
constexpr double kExactVelocity = 5e-8; // m/s

using Vector = std::array<double, 3>;

Vector operator+(Vector a, Vector b)
{
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}

Vector operator*(double s, Vector a)
{
    return {s * a[0], s * a[1], s * a[2]};
}

Vector cross(Vector a, Vector b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

double dot(Vector a, Vector b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

double norm(Vector a)
{
    return std::sqrt(dot(a, a));
}

struct Quaternion {
    double w;
    Vector v;
};

Quaternion operator*(Quaternion a, Quaternion b)
{
    return {a.w * b.w - dot(a.v, b.v), a.w * b.v + b.w * a.v + cross(a.v, b.v)};
}

Quaternion from_rotation_vector(Vector r)
{
    const double angle = norm(r);
    return angle == 0 ? Quaternion{1, {}} : Quaternion{cos(angle / 2), sin(angle / 2) / angle * r};
}

Vector to_rotation_vector(Quaternion q)
{
    const double sine = norm(q.v);
    return sine == 0 ? Vector{} : 2 * std::atan2(sine, q.w) / sine * q.v;
}

Vector rotate(Quaternion q, Vector a)
{
    return a + 2.0 * cross(q.v, cross(q.v, a) + q.w * a);
}

/// Rate and force at a time in seconds.
struct Motion {
    std::function<Vector(double)> rate, force;
};

struct Delta {
    Vector angle, velocity;
};

/// What the firmware makes of the interval that begins at @p start.
Delta integrated(const Motion &motion, double start)
{
    const auto single = [](Vector a) {
        return vec3_t{static_cast<float>(a[0]), static_cast<float>(a[1]), static_cast<float>(a[2])};
    };
    std::array<motion_t, kSteps + 1> samples{};
    for (int i = 0; auto &sample : samples) {
        const double time = start + kPeriod * i++;
        sample = {single(motion.rate(time)), single(motion.force(time))};
    }
    const delta_t delta = strapdown_integrate(samples.data(), kSteps, static_cast<float>(kPeriod));
    return {{delta.angle.x, delta.angle.y, delta.angle.z},
            {delta.velocity.x, delta.velocity.y, delta.velocity.z}};
}

/// The same interval in 4000 steps of double precision, each of them a turn around a fixed axis.
Delta truth(const Motion &motion, double start)
{
    constexpr int    kParts = 4000;
    constexpr double kPart = kSteps * kPeriod / kParts;

    Quaternion attitude{1, {}};
    Vector     velocity{};
    for (int i = 0; i < kParts; ++i) {
        const double     middle = start + (i + 0.5) * kPart;
        const Quaternion half_turn = from_rotation_vector(kPart / 2 * motion.rate(middle));
        attitude = attitude * half_turn;
        velocity = velocity + kPart * rotate(attitude, motion.force(middle));
        attitude = attitude * half_turn;
    }
    return {to_rotation_vector(attitude), velocity};
}

double distance(Vector a, Vector b)
{
    return norm(a + -1.0 * b);
}

TEST(Strapdown, FeelsOnlyGravityAtRest)
{
    const Motion rest{[](double) { return Vector{}; }, [](double) { return Vector{0, 0, 9.81}; }};
    const Delta  delta = integrated(rest, 0);
    EXPECT_EQ(delta.angle, Vector{});
    EXPECT_LT(distance(delta.velocity, {0, 0, 9.81 * kSteps * kPeriod}), 1e-8);
}

TEST(Strapdown, FollowsATurnAtFullRate)
{
    const Motion turn{[](double) { return kRate / 3 * Vector{1, -2, 2}; },
                      [](double) { return kForce / 3 * Vector{2, 1, -2}; }};
    const Delta  delta = integrated(turn, 0), expected = truth(turn, 0);
    EXPECT_LT(distance(delta.angle, expected.angle), kExactAngle);
    EXPECT_LT(distance(delta.velocity, expected.velocity), kExactVelocity);
}

/// Rate and force that change at random from sample to sample, and linearly in between.
Motion random_motion(std::mt19937 &random)
{
    const auto line = [&](double size) {
        std::uniform_real_distribution<double> part(-size, size);
        std::array<Vector, kSteps + 1>         points;
        for (Vector &point : points) {
            point = {part(random), part(random), part(random)};
        }
        return [points](double time) {
            const auto   i = std::min(static_cast<std::size_t>(time / kPeriod), points.size() - 2);
            const double rest = time / kPeriod - static_cast<double>(i);
            return (1 - rest) * points[i] + rest * points[i + 1];
        };
    };
    return {line(kRate / std::sqrt(3.0)), line(kForce / std::sqrt(3.0))};
}

/// That is what the formulas assume, so nothing is left but the ends of the series and the rounding.
TEST(Strapdown, IsExactIfTheMotionIsLinearBetweenTheSamples)
{
    std::mt19937 random; // the same numbers every time
    for (int i = 0; i < 200; ++i) {
        const Motion motion = random_motion(random);
        const Delta  delta = integrated(motion, 0), expected = truth(motion, 0);
        ASSERT_LT(distance(delta.angle, expected.angle), kExactAngle) << "motion " << i;
        ASSERT_LT(distance(delta.velocity, expected.velocity), kExactVelocity) << "motion " << i;
    }
}

/// The axis of the turn goes around in the x-y plane. That turns the body around z, too, although its
/// rate has no part along z.
TEST(Strapdown, KeepsTheTurnThatConingMakes)
{
    const Motion coning{
        [](double t) { return kRate * Vector{cos(kTenHertz * t), sin(kTenHertz * t), 0}; },
        [](double) { return Vector{}; }};
    for (const double start : {0.0, 0.013, 0.061}) {
        const Delta delta = integrated(coning, start), expected = truth(coning, start);
        EXPECT_GT(std::abs(expected.angle[2]), 1e-5);
        EXPECT_NEAR(delta.angle[2], expected.angle[2], 4e-8);
    }
}

/// Rolling around x and shaking along y in the same rhythm pushes along z.
TEST(Strapdown, KeepsThePushThatScullingMakes)
{
    const Motion sculling{[](double t) { return Vector{kRate * cos(kTenHertz * t), 0, 0}; },
                          [](double t) { return Vector{0, kForce * cos(kTenHertz * t), 0}; }};
    for (const double start : {0.0, 0.013, 0.061}) {
        const Delta delta = integrated(sculling, start), expected = truth(sculling, start);
        EXPECT_GT(std::abs(expected.velocity[2]), 1e-5);
        EXPECT_NEAR(delta.velocity[2], expected.velocity[2], 4e-7);
    }
}

/// What is left comes from the motion between the samples, which is taken as linear. The limits are the
/// noise of the sensor in one increment, from its typical densities of 2.8 mdeg/s and 60 ug per root of
/// a hertz (DS13510 table 3).
TEST(Strapdown, IsBetterThanTheSensorInAStrongMotion)
{
    const Motion strong{
        [](double t) { return kRate / 2 * Vector{sin(40 * t), sin(55 * t + 1), cos(63 * t)}; },
        [](double t) { return kForce / 2 * Vector{cos(60 * t), sin(35 * t + 2), sin(50 * t)}; }};
    constexpr double kDuration = kSteps * kPeriod;
    const double     angle_noise = 2.8e-3 * std::numbers::pi / 180 * std::sqrt(kDuration / 2);
    const double     velocity_noise = 60e-6 * 9.80665 * std::sqrt(kDuration / 2);
    for (int i = 0; i < 100; ++i) {
        const double start = i * kDuration;
        const Delta  delta = integrated(strong, start), expected = truth(strong, start);
        ASSERT_LT(distance(delta.angle, expected.angle), angle_noise) << "at " << start << " s";
        ASSERT_LT(distance(delta.velocity, expected.velocity), velocity_noise) << "at " << start;
    }
}

} // namespace
