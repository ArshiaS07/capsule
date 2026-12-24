// What the messages of a recording tell.
#pragma once

#include <capsule/messages.hpp>

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace capsule {

/// A time without increments.
struct Hole {
    ChipTime start;
    ChipTime end;
};

struct Summary {
    std::size_t increments = 0;
    ChipTime start;  ///< of the first increment
    ChipTime end;    ///< of the last one
    std::vector<Hole> holes;

    float fastest = 0;            ///< rad/s
    float hardest = 0;            ///< m/s^2
    std::size_t clipped = 0;      ///< increments with an axis at the end of its range
    std::bitset<6> clipped_axes;  ///< and which axes, as in Increment
    float coldest = std::numeric_limits<float>::infinity();  ///< degrees Celsius
    float warmest = -std::numeric_limits<float>::infinity();

    std::size_t reports = 0;
    std::optional<Status> first;  ///< counts what was before the recording
    std::optional<Status> last;
    std::uint16_t most_words = 0;  ///< in the queue of the sensor
};

/// Takes the next message into account.
void add(Summary& summary, const Message& message);

}  // namespace capsule
