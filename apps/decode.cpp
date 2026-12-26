// capsule-decode: a recording of the capsule as a table, and what is missing in it.

#include "summary.hpp"
#include "table.hpp"

#include <capsule/decoder.hpp>
#include <pl_record.hpp>

#include <chrono>
#include <cstdio>
#include <iostream>
#include <numbers>
#include <print>
#include <string>
#include <string_view>
#include <variant>

using namespace capsule;

namespace {

constexpr double kDegree = std::numbers::pi / 180;  // rad
constexpr double kGravity = 9.80665;                // m/s^2, the standard one

using Seconds = std::chrono::duration<double>;

/// Lines of a name and a value, which are also YAML.
void print_report(const pl::record::Reader& recording, const Summary& summary,
                  const LineReport& line) {
    std::println(stderr, "started: {:%F %T} UTC",
                 std::chrono::floor<std::chrono::seconds>(recording.started_at()));
    Seconds missing{};
    for (const Hole& hole : summary.holes) {
        missing += hole.end - hole.start;
    }
    std::println(stderr, "rows: {}", summary.increments);
    std::println(stderr, "gaps: {}", summary.holes.size());
    std::println(stderr, "missing [s]: {:.4f}", missing.count());
    std::println(stderr, "clipped: {}", summary.clipped);
    std::println(stderr, "damaged frames: {}", line.damaged);
    std::println(stderr, "lost frames: {}", line.lost);
    if (summary.last) {
        std::println(stderr, "gyroscope range [rad/s]: {:.6g}", summary.last->gyro_range * kDegree);
        std::println(stderr, "accelerometer range [m/s^2]: {:.6g}",
                     summary.last->accel_range * kGravity);
    }
}

int run(const std::string& path) {
    auto recording = pl::record::Reader::open(path);
    if (!recording) {
        std::println(stderr, "{}", recording.error());
        return 1;
    }
    write_header(std::cout);
    Decoder decoder;
    Summary summary;
    while (const auto chunk = recording->next()) {
        for (const Message& message : decoder.decode(chunk->bytes)) {
            add(summary, message);
            if (const auto* increment = std::get_if<Increment>(&message)) {
                write_row(std::cout, *increment, chunk->arrival);
            }
        }
    }
    if (!std::cout.flush()) {
        std::println(stderr, "the table cannot be written, it is not complete");
        return 1;
    }
    if (summary.increments == 0) {
        std::println(stderr, "{}: no increment in {} bytes", path, decoder.report().bytes);
        return 1;
    }
    print_report(*recording, summary, decoder.report());
    if (recording->damaged()) {
        std::println(stderr, "unreadable bytes at the end: {}", recording->unread_bytes());
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2 || std::string_view(argv[1]).starts_with('-')) {
        std::println(stderr, "usage: capsule-decode FILE.bsr > TABLE.csv");
        return 2;
    }
    return run(argv[1]);
}
