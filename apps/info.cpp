// capsule-info: what is in a recording of the capsule, what is missing, and why.

#include "summary.hpp"

#include <capsule/decoder.hpp>
#include <pl_record.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <numbers>
#include <print>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

using namespace capsule;
using std::chrono::floor;
using std::chrono::seconds;

namespace {

constexpr float kDegreesInRadian = 180 / std::numbers::pi_v<float>;
constexpr float kGravity = 9.80665F;  // m/s^2, the standard one

struct Count {
    std::uint32_t Status::* value;
    std::string_view meaning;
};

constexpr Count kCounts[] = {
    {&Status::overflows, "the queue of the sensor was full"},
    {&Status::failures, "a transfer from the sensor failed"},
    {&Status::refused, "the samples made no sense"},
    {&Status::wrong_settings, "the sensor had lost its settings"},
    {&Status::out_of_step, "the samples did not come at their times"},
    {&Status::sensor_starts, "the sensor was started again"},
    {&Status::not_sent, "the PC did not take a frame"},
};

constexpr std::string_view kAxes[] = {"gyroscope x",     "gyroscope y",     "gyroscope z",
                                      "accelerometer x", "accelerometer y", "accelerometer z"};

std::string_view text_of(StartReason reason) {
    switch (reason) {
    case StartReason::power:
        return "the power";
    case StartReason::button:
        return "the button";
    case StartReason::watchdog:
        return "the watchdog, because the program hung";
    case StartReason::fault:
        return "a fault of the program, see its log";
    case StartReason::software:
        return "a debug probe";
    }
    return "an unknown reason";
}

template <typename... Args>
void print_line(std::string_view name, std::format_string<Args...> format, Args&&... args) {
    std::println("  {:<11} {}", name, std::format(format, std::forward<Args>(args)...));
}

void print_capsule(const Status& status) {
    print_line("firmware", "{}, running for {:%T}, started by {}",
               status.build == 0 ? "changed after its commit" : std::format("{:08x}", status.build),
               floor<seconds>(status.time.time_since_epoch()), text_of(status.start_reason));
    print_line("sensor", "{} samples a second, up to {} °/s and {} g", status.rate,
               status.gyro_range, status.accel_range);
}

void print_holes(const Summary& summary) {
    constexpr std::size_t kMost = 10;
    if (summary.holes.empty()) {
        print_line("missing", "nothing");
    }
    std::string_view name = "missing";
    for (const Hole& hole : summary.holes | std::views::take(kMost)) {
        print_line(std::exchange(name, ""), "{:.4f} s at {:%T}",
                   std::chrono::duration<double>(hole.end - hole.start).count(),
                   floor<std::chrono::milliseconds>(hole.start - summary.start));
    }
    if (summary.holes.size() > kMost) {
        print_line("", "and {} times more", summary.holes.size() - kMost);
    }
}

/// What the capsule has counted from its first report to its last one.
void print_reasons(const Status& first, const Status& last) {
    std::string_view name = "why";
    for (const Count& count : kCounts) {
        if (const std::uint32_t times = last.*count.value - first.*count.value; times > 0) {
            print_line(std::exchange(name, ""), "{}: {}", count.meaning, times);
        }
    }
    if (first.sensor_starts > 1) {
        print_line("before", "the sensor was started {} times", first.sensor_starts);
    }
}

void print_line_report(const LineReport& line) {
    if (line.damaged > 0 || line.lost > 0) {
        print_line("line", "{} frames damaged, {} missing", line.damaged, line.lost);
    }
    if (line.unknown > 0) {
        print_line("unknown", "{} frames that this program does not know", line.unknown);
    }
}

void print_motion(const Summary& summary) {
    print_line("largest", "{:.1f} °/s, {:.2f} g", summary.fastest * kDegreesInRadian,
               summary.hardest / kGravity);
    if (summary.clipped > 0) {
        std::string axes;
        for (const auto& [axis, name] : std::views::enumerate(kAxes)) {
            if (summary.clipped_axes[static_cast<std::size_t>(axis)]) {
                axes += std::format("{}{}", axes.empty() ? "" : ", ", name);
            }
        }
        print_line("clipped", "{}, in {} increments", axes, summary.clipped);
    }
}

void print_summary(const Summary& summary, const LineReport& line) {
    if (summary.last) {
        print_capsule(*summary.last);
    }
    print_line("received", "{} increments in {:%T}, {} reports", summary.increments,
               floor<std::chrono::milliseconds>(summary.end - summary.start), summary.reports);
    print_holes(summary);
    if (summary.first && summary.last) {
        print_reasons(*summary.first, *summary.last);
        print_line("queue", "{} of 256 words at most", summary.most_words);
    }
    print_line_report(line);
    if (summary.increments > 0) {
        print_motion(summary);
        print_line("temperature", "{:.1f} to {:.1f} °C", summary.coldest, summary.warmest);
    }
}

int run(const std::string& path) {
    auto recording = pl::record::Reader::open(path);
    if (!recording) {
        std::println(stderr, "{}", recording.error());
        return 1;
    }
    Decoder decoder;
    Summary summary;
    while (const auto chunk = recording->next()) {
        for (const Message& message : decoder.decode(chunk->bytes)) {
            add(summary, message);
        }
    }

    const LineReport line = decoder.report();
    if (line.messages == 0) {
        std::println(stderr, "{}: no message of the capsule in {} bytes", path, line.bytes);
        return 1;
    }
    std::println("{}, {:%F %T} UTC", path, floor<seconds>(recording->started_at()));
    print_summary(summary, line);
    if (recording->damaged()) {
        std::println("The recording is damaged. {} bytes after this cannot be read.",
                     recording->unread_bytes());
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2 || std::string_view(argv[1]).starts_with('-')) {
        std::println(stderr, "usage: capsule-info FILE.bsr");
        return 2;
    }
    return run(argv[1]);
}
