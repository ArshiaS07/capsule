#include <capsule/decoder.hpp>

#include "core/hex.test.hpp"

#include <message.h>
#include <pl_link.h>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <ranges>
#include <utility>
#include <vector>

using namespace capsule;
using std::chrono::nanoseconds;
using testing::ElementsAre;
using testing::FieldsAre;
using testing::IsEmpty;
using testing::SizeIs;
using testing::VariantWith;

namespace {

using Bytes = std::vector<std::uint8_t>;

/// The capsule, as far as its line shows it.
class Sender {
public:
    Sender() { pl_link_encoder_init(&encoder_); }

    Bytes frame(std::uint8_t id, const Bytes& payload) {
        Bytes out(PL_LINK_FRAME_SIZE(payload.size()));
        out.resize(
            pl_link_encode(&encoder_, out.data(), out.size(), id, payload.data(), payload.size()));
        return out;
    }

    /// An increment that ends `number` intervals after the start. All of its bytes are used.
    Bytes increment(int number) {
        const auto n = static_cast<float>(number);
        const increment_t in{.end_ns = 2'500'000ULL * static_cast<unsigned>(number),
                             .duration_ns = 2'500'000,
                             .clipped = static_cast<std::uint8_t>(number % 64),
                             .delta = {.angle = {n, -n, n / 3}, .velocity = {1 / n, n * n, -n / 7}},
                             .temperature_c = 24 + n / 256};
        Bytes payload(MESSAGE_INCREMENT_BYTES);
        message_put_increment(payload.data(), &in);
        return frame(MESSAGE_INCREMENT, payload);
    }

    Bytes status(std::uint32_t bursts) {
        const status_t in{.time_ns = 2'500'000ULL * bursts,
                          .build = 0x264D1E69,
                          .start_reason = START_POWER,
                          .counts = {.bursts = bursts, .stops = {}, .most_words = 16},
                          .sensor_starts = 1,
                          .not_sent = 0};
        Bytes payload(MESSAGE_STATUS_BYTES);
        message_put_status(payload.data(), &in);
        return frame(MESSAGE_STATUS, payload);
    }

    /// A second of its stream, shorter than the real one: a status and `increments` increments.
    Bytes stream(int increments) {
        Bytes out = status(1);
        for (int number = 1; number <= increments; ++number) {
            out.append_range(increment(number));
        }
        return out;
    }

private:
    pl_link_encoder_t encoder_{};
};

std::vector<Message> decode(Decoder& decoder, std::span<const std::uint8_t> bytes) {
    return decoder.decode(std::as_bytes(bytes));
}

/// What tells the messages of a Sender apart: the number of an increment, 0 for a status.
std::vector<int> numbers(const std::vector<Message>& messages) {
    std::vector<int> out;
    for (const Message& message : messages) {
        const auto* increment = std::get_if<Increment>(&message);
        out.push_back(increment ? static_cast<int>(increment->angle[0]) : 0);
    }
    return out;
}

TEST(Decoder, ReadsTheIncrementOfTheProtocol) {
    Decoder decoder;
    const auto messages = decode(decoder, Sender().frame(MESSAGE_INCREMENT, example("INCREMENT")));
    ASSERT_THAT(messages, ElementsAre(VariantWith<Increment>(testing::_)));
    const auto& increment = std::get<Increment>(messages[0]);
    EXPECT_EQ(increment.end, ChipTime(nanoseconds(734'117'591'000)));
    EXPECT_EQ(increment.duration, nanoseconds(2'500'000));
    EXPECT_EQ(increment.start(), ChipTime(nanoseconds(734'115'091'000)));
    EXPECT_EQ(increment.clipped, 0b001010);  // gyroscope y, accelerometer x
    EXPECT_EQ(increment.angle, (Vector{0.001F, -0.002F, 0.003F}));
    EXPECT_EQ(increment.velocity, (Vector{0.01F, -0.02F, 0.0245F}));
    EXPECT_EQ(increment.temperature, 24.25F);
}

TEST(Decoder, ReadsTheStatusOfTheProtocol) {
    Decoder decoder;
    const auto messages = decode(decoder, Sender().frame(MESSAGE_STATUS, example("STATUS")));
    // In the order of the table.
    EXPECT_THAT(messages,
                ElementsAre(VariantWith<Status>(FieldsAre(
                    ChipTime(nanoseconds(735'000'000'000)), 0x264D1E69, StartReason::watchdog, 3200,
                    8, 1000, 8, 38, 292'117, 2, 3, 4, 5, 6, 21, 70'000))));
}

TEST(Decoder, ReadsEveryStartReason) {
    Sender sender;
    Decoder decoder;
    for (std::uint8_t reason = START_POWER; reason <= START_SOFTWARE; ++reason) {
        Bytes status = example("STATUS");
        status.at(13) = reason;
        const auto messages = decode(decoder, sender.frame(MESSAGE_STATUS, status));
        ASSERT_THAT(messages, ElementsAre(VariantWith<Status>(testing::_)));
        EXPECT_EQ(std::get<Status>(messages[0]).start_reason, StartReason{reason});
    }
}

TEST(Decoder, TakesPiecesOfAnySize) {
    const Bytes stream = Sender().stream(50);
    Decoder whole;
    const auto expected = numbers(decode(whole, stream));
    ASSERT_THAT(expected, SizeIs(51));
    for (const int size : {1, 2, 7, 53, 64, 1000}) {
        Decoder decoder;
        std::vector<Message> messages;
        for (const auto piece : stream | std::views::chunk(size)) {
            messages.append_range(decode(decoder, piece));
        }
        EXPECT_EQ(numbers(messages), expected) << size;
        EXPECT_EQ(decoder.report().bytes, stream.size());
        EXPECT_EQ(decoder.report().messages, 51U);
        EXPECT_EQ(decoder.report().lost, 0U);
    }
}

TEST(Decoder, BeginsAnywhereInTheStream) {
    const Bytes stream = Sender().stream(4);
    for (std::size_t begin = 1; begin < stream.size(); ++begin) {
        // The increments that lie behind the beginning as a whole.
        std::vector<int> expected;
        for (std::size_t at = PL_LINK_FRAME_SIZE(MESSAGE_STATUS_BYTES), number = 1; number <= 4;
             at += PL_LINK_FRAME_SIZE(MESSAGE_INCREMENT_BYTES), ++number) {
            if (at >= begin) {
                expected.push_back(static_cast<int>(number));
            }
        }
        Decoder decoder;
        EXPECT_EQ(numbers(decode(decoder, std::span(stream).subspan(begin))), expected) << begin;
        EXPECT_EQ(decoder.report().damaged, 0U) << begin;
    }
}

TEST(Decoder, NeverHandsOutADamagedMessage) {
    const Bytes stream = Sender().stream(3);
    std::vector<int> all{0, 1, 2, 3};
    for (std::size_t at = 0; at < stream.size(); ++at) {
        for (int change = 1; change < 256; ++change) {
            Bytes damaged = stream;
            damaged[at] ^= static_cast<std::uint8_t>(change);
            Decoder decoder;
            const auto got = numbers(decode(decoder, damaged));
            // Those that arrived are some of those that were sent, in their order.
            ASSERT_TRUE(std::ranges::includes(all, got)) << at << " ^ " << change;
            ASSERT_GE(got.size(), 2U) << at << " ^ " << change;
        }
    }
}

/// A frame that has its form, but not the contents that were sent.
Bytes frame_with_wrong_sum(Sender& sender) {
    Bytes frame = sender.frame(MESSAGE_INCREMENT, Bytes(MESSAGE_INCREMENT_BYTES, 0x55));
    frame[20] = 0x54;
    return frame;
}

TEST(Decoder, CountsWhatIsMissingAndDamaged) {
    Sender sender;
    const Bytes first = sender.status(1);
    sender.increment(1);  // lost on the way
    const Bytes damaged = frame_with_wrong_sum(sender);
    const Bytes last = sender.increment(3);

    Decoder decoder;
    Bytes stream = first;
    stream.append_range(damaged);
    stream.append_range(last);
    EXPECT_EQ(numbers(decode(decoder, stream)), (std::vector{0, 3}));
    EXPECT_EQ(decoder.report().messages, 2U);
    EXPECT_EQ(decoder.report().damaged, 1U);
    EXPECT_EQ(decoder.report().lost, 2U);
    EXPECT_EQ(decoder.report().unknown, 0U);
}

TEST(Decoder, CountsEveryKindOfDamage) {
    Sender sender;
    Bytes wrong_form = sender.increment(1);
    wrong_form[0] = 0xFF;  // the first block would be longer than the frame
    Bytes too_long(1000, 0x11);
    too_long.push_back(0);
    Decoder decoder;
    decode(decoder, sender.status(1));
    std::uint64_t damaged = 0;
    for (const Bytes& frame : {frame_with_wrong_sum(sender), wrong_form, too_long}) {
        EXPECT_THAT(decode(decoder, frame), IsEmpty());
        EXPECT_EQ(decoder.report().damaged, ++damaged);
    }
}

TEST(Decoder, TakesOnlyMessagesThatItKnows) {
    const Bytes increment = example("INCREMENT");
    const Bytes status = example("STATUS");
    const auto with = [](Bytes payload, std::size_t at, std::uint8_t value) {
        payload.at(at) = value;
        return payload;
    };
    const auto resized = [](Bytes payload, std::size_t size) {
        payload.resize(size);
        return payload;
    };
    Sender sender;
    Decoder decoder;
    std::uint64_t unknown = 0;
    for (const auto& [id, payload] : std::vector<std::pair<int, Bytes>>{
             {0x00, increment},
             {0x02, status},
             {0x11, increment},
             {0x90, increment},
             {MESSAGE_INCREMENT, {}},
             {MESSAGE_INCREMENT, resized(increment, MESSAGE_INCREMENT_BYTES - 1)},
             {MESSAGE_INCREMENT, resized(increment, MESSAGE_INCREMENT_BYTES + 1)},
             {MESSAGE_STATUS, {}},
             {MESSAGE_STATUS, resized(status, MESSAGE_STATUS_BYTES - 1)},
             {MESSAGE_STATUS, resized(status, MESSAGE_STATUS_BYTES + 4)},
             {MESSAGE_STATUS, resized(status, 247)},
             {MESSAGE_STATUS, with(status, 12, MESSAGE_VERSION - 1)},
             {MESSAGE_STATUS, with(status, 12, MESSAGE_VERSION + 1)},
             {MESSAGE_STATUS, with(status, 13, 0)},
             {MESSAGE_STATUS, with(status, 13, 6)},
         }) {
        EXPECT_THAT(decode(decoder, sender.frame(static_cast<std::uint8_t>(id), payload)),
                    IsEmpty());
        EXPECT_EQ(decoder.report().unknown, ++unknown);
    }
    EXPECT_EQ(decoder.report().damaged, 0U);
    EXPECT_EQ(decoder.report().messages, 0U);
}

TEST(Decoder, TakesNoIncrementsOfAnotherVersion) {
    Bytes other = example("STATUS");
    other.at(12) = MESSAGE_VERSION + 1;
    Sender sender;
    Decoder decoder;
    EXPECT_EQ(numbers(decode(decoder, sender.increment(1))), (std::vector{1}));
    EXPECT_THAT(decode(decoder, sender.frame(MESSAGE_STATUS, other)), IsEmpty());
    EXPECT_THAT(decode(decoder, sender.increment(2)), IsEmpty());
    EXPECT_EQ(decoder.report().unknown, 2U);
    EXPECT_EQ(numbers(decode(decoder, sender.status(3))), (std::vector{0}));
    EXPECT_EQ(numbers(decode(decoder, sender.increment(3))), (std::vector{3}));
}

TEST(Decoder, FindsNothingInNoise) {
    std::mt19937 random(1);
    Bytes noise(1'000'000);
    std::ranges::generate(noise, [&] { return static_cast<std::uint8_t>(random()); });
    Decoder decoder;
    EXPECT_THAT(decode(decoder, noise), IsEmpty());
    EXPECT_GT(decoder.report().damaged, 1000U);
}

}  // namespace
