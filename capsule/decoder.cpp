#include <capsule/decoder.hpp>

#include <message.h>
#include <pl_byteorder.h>
#include <pl_link.h>

#include <array>
#include <optional>

namespace capsule {
namespace {

using Payload = std::span<const std::uint8_t>;
using std::chrono::nanoseconds;

ChipTime get_time(const std::uint8_t* in) {
    return ChipTime(nanoseconds(pl_byteorder_get_u64le(in)));
}

Vector get_vector(const std::uint8_t* in) {
    return {pl_byteorder_get_f32le(in), pl_byteorder_get_f32le(in + 4),
            pl_byteorder_get_f32le(in + 8)};
}

// Both return nothing if the payload is of another version. The places of the numbers are those in the
// tables of docs/protocol.md.

std::optional<Increment> read_increment(Payload in) {
    if (in.size() != MESSAGE_INCREMENT_BYTES) {
        return std::nullopt;
    }
    return Increment{.end = get_time(&in[0]),
                     .duration = nanoseconds(pl_byteorder_get_u32le(&in[8])),
                     .clipped = pl_byteorder_get_u32le(&in[12]),
                     .angle = get_vector(&in[16]),
                     .velocity = get_vector(&in[28]),
                     .temperature = pl_byteorder_get_f32le(&in[40])};
}

std::optional<Status> read_status(Payload in) {
    if (in.size() != MESSAGE_STATUS_BYTES || in[12] != MESSAGE_VERSION || in[13] < START_POWER ||
        in[13] > START_SOFTWARE) {
        return std::nullopt;
    }
    return Status{.time = get_time(&in[0]),
                  .build = pl_byteorder_get_u32le(&in[8]),
                  .start_reason = StartReason{in[13]},
                  .rate = pl_byteorder_get_u16le(&in[14]),
                  .samples_per_increment = pl_byteorder_get_u16le(&in[16]),
                  .gyro_range = pl_byteorder_get_u16le(&in[18]),
                  .accel_range = pl_byteorder_get_u16le(&in[20]),
                  .most_words = pl_byteorder_get_u16le(&in[22]),
                  .bursts = pl_byteorder_get_u32le(&in[24]),
                  .overflows = pl_byteorder_get_u32le(&in[28]),
                  .failures = pl_byteorder_get_u32le(&in[32]),
                  .refused = pl_byteorder_get_u32le(&in[36]),
                  .wrong_settings = pl_byteorder_get_u32le(&in[40]),
                  .out_of_step = pl_byteorder_get_u32le(&in[44]),
                  .sensor_starts = pl_byteorder_get_u32le(&in[48]),
                  .not_sent = pl_byteorder_get_u32le(&in[52])};
}

// Longer than our messages. Those of another version may be longer, too, and a frame that does not fit
// into the buffer would count as damaged.
constexpr std::size_t kLongestPayload = 247;

}  // namespace

/// Finds the frames, and knows of which version the messages in them are.
struct Decoder::Link {
    Link() { pl_link_decoder_init(&decoder, buffer.data(), buffer.size()); }

    std::optional<Message> read(const pl_link_frame_t& frame) {
        const Payload payload(frame.payload, frame.len);
        switch (frame.id) {
        case MESSAGE_STATUS: {
            const auto status = read_status(payload);
            known_version = status.has_value();
            return status;
        }
        case MESSAGE_INCREMENT:
            return known_version ? read_increment(payload) : std::nullopt;
        default:
            return std::nullopt;
        }
    }

    pl_link_decoder_t decoder;  // has the address of the buffer, so it cannot be moved
    std::array<std::uint8_t, PL_LINK_DECODER_BUFFER_SIZE(kLongestPayload)> buffer;
    bool known_version = true;  // only a status tells it, so it is assumed until the first one
};

void Decoder::DeleteLink::operator()(Link* link) const {
    delete link;
}

Decoder::Decoder() : link_(new Link) {
}

std::vector<Message> Decoder::decode(std::span<const std::byte> bytes) {
    std::vector<Message> messages;
    report_.bytes += bytes.size();
    pl_link_status_t status{};
    do {
        std::size_t used = 0;
        pl_link_frame_t frame;
        status = pl_link_decoder_write(&link_->decoder, bytes.data(), bytes.size(), &used, &frame);
        bytes = bytes.subspan(used);
        if (status == PL_LINK_OK) {
            if (const auto message = link_->read(frame)) {
                messages.push_back(*message);
            } else {
                ++report_.unknown;
            }
        }
    } while (status != PL_LINK_PENDING);
    report_.messages += messages.size();
    return messages;
}

LineReport Decoder::report() const {
    pl_link_stats_t link;
    pl_link_decoder_stats(&link_->decoder, &link);
    LineReport report = report_;
    report.damaged = std::uint64_t{link.malformed} + link.overflows + link.crc_errors;
    report.lost = link.lost;
    return report;
}

}  // namespace capsule
