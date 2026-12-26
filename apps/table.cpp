#include "table.hpp"

#include <print>

namespace capsule {
namespace {

constexpr float kKelvinAtZeroCelsius = 273.15F;

}  // namespace

void write_header(std::ostream& out) {
    std::println(out, "sent [ns],received [ns],duration [ns],"
                      "angle_x [rad],angle_y [rad],angle_z [rad],"
                      "velocity_x [m/s],velocity_y [m/s],velocity_z [m/s],"
                      "clipped,temperature [K]");
}

void write_row(std::ostream& out, const Increment& increment,
               std::chrono::steady_clock::time_point received) {
    using std::chrono::duration_cast, std::chrono::nanoseconds;
    const auto& [end, duration, clipped, angle, velocity, temperature] = increment;
    // Without a precision a float gets the digits that it needs to be read as the same number.
    std::println(out, "{},{},{},{},{},{},{},{},{},{},{:.2f}", end.time_since_epoch().count(),
                 duration_cast<nanoseconds>(received.time_since_epoch()).count(), duration.count(),
                 angle[0], angle[1], angle[2], velocity[0], velocity[1], velocity[2],
                 clipped.to_ulong(), temperature + kKelvinAtZeroCelsius);
}

}  // namespace capsule
