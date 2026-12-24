#include "summary.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <variant>

namespace capsule {
namespace {

float length_of(const Vector& vector) {
    return std::hypot(vector[0], vector[1], vector[2]);
}

void add(Summary& summary, const Increment& increment) {
    if (summary.increments == 0) {
        summary.start = increment.start();
    } else if (increment.start() != summary.end) {
        summary.holes.push_back({.start = summary.end, .end = increment.start()});
    }
    summary.end = increment.end;
    ++summary.increments;

    const float seconds = std::chrono::duration<float>(increment.duration).count();
    summary.fastest = std::max(summary.fastest, length_of(increment.angle) / seconds);
    summary.hardest = std::max(summary.hardest, length_of(increment.velocity) / seconds);
    summary.clipped += increment.clipped.any() ? 1 : 0;
    summary.clipped_axes |= increment.clipped;
    summary.coldest = std::min(summary.coldest, increment.temperature);
    summary.warmest = std::max(summary.warmest, increment.temperature);
}

void add(Summary& summary, const Status& status) {
    ++summary.reports;
    if (!summary.first) {
        summary.first = status;
    }
    summary.last = status;
    summary.most_words = std::max(summary.most_words, status.most_words);
}

}  // namespace

void add(Summary& summary, const Message& message) {
    std::visit([&](const auto& kind) { add(summary, kind); }, message);
}

}  // namespace capsule
