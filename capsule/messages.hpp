// What the capsule says: 400 increments a second, and once a second how it is doing.
//
// docs/protocol.md describes both messages.
#pragma once

#include <array>
#include <bitset>
#include <chrono>
#include <cstdint>
#include <variant>

namespace capsule {

/// The clock of the capsule's chip, which begins at 0 when the chip starts. As std::chrono::local_t it
/// only keeps its times apart from those of other clocks. Nobody can ask it for the time.
struct ChipClock {};

using ChipTime = std::chrono::time_point<ChipClock, std::chrono::nanoseconds>;

/// x, y, z along the axes of the sensor.
using Vector = std::array<float, 3>;

/// How far the sensor turned and how hard it was pushed in one interval.
struct Increment {
    ChipTime end;  ///< when the last sample of the interval was taken
    std::chrono::nanoseconds duration;
    std::bitset<6>
        clipped;        ///< axes at the end of their range: gyroscope x y z, accelerometer x y z
    Vector angle;       ///< rad, the turn as a rotation vector
    Vector velocity;    ///< m/s, the integral of the specific force, in the axes at the start
    float temperature;  ///< degrees Celsius, of the sensor

    /// This is the end of the increment before, or data is missing between the two.
    ChipTime start() const { return end - duration; }
};

enum class StartReason : std::uint8_t { power = 1, button, watchdog, fault, software };

/// What the capsule is and how it is doing. The counts are since the start of the chip.
struct Status {
    ChipTime time;
    std::uint32_t build;  ///< the first 8 digits of the firmware's commit, 0 if a file was changed
    StartReason start_reason;

    std::uint16_t rate;  ///< samples a second
    std::uint16_t samples_per_increment;
    std::uint16_t gyro_range;   ///< degrees a second
    std::uint16_t accel_range;  ///< g
    std::uint16_t most_words;   ///< in the sensor's queue of 256, since the last status

    std::uint32_t bursts;  ///< read from the sensor, one for each increment

    // Why data was lost. After each of these the sensor is started again.
    std::uint32_t overflows;       ///< the sensor's queue was full
    std::uint32_t failures;        ///< a transfer from the sensor failed
    std::uint32_t refused;         ///< the contents of a burst made no sense
    std::uint32_t wrong_settings;  ///< the sensor had lost some
    std::uint32_t out_of_step;     ///< the samples did not come at their times

    std::uint32_t sensor_starts;
    std::uint32_t not_sent;  ///< frames that the PC did not take
};

using Message = std::variant<Increment, Status>;

}  // namespace capsule
