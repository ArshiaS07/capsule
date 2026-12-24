// Bytes to messages.
#pragma once

#include <capsule/messages.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace capsule {

/// What came over the line, and what of it was of no use.
struct LineReport {
    std::uint64_t bytes = 0;
    std::uint64_t messages = 0;
    std::uint64_t damaged = 0;  ///< frames that are not as they were sent
    std::uint64_t lost = 0;     ///< frames missing between two good ones, the damaged ones included
    std::uint64_t unknown = 0;  ///< good frames that are not of the version this decoder knows
};

/// Takes a stream in pieces of any size, from anywhere in it.
class Decoder {
public:
    Decoder();

    /// The messages that these bytes complete, in the order of the stream.
    std::vector<Message> decode(std::span<const std::byte> bytes);

    LineReport report() const;

private:
    struct Link;
    struct DeleteLink {
        void operator()(Link* link) const;
    };

    std::unique_ptr<Link, DeleteLink> link_;
    LineReport report_;  // without what the link counts
};

}  // namespace capsule
