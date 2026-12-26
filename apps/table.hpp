// Increments as a table: text with commas, a row for each.
//
// docs/table.md describes it.
#pragma once

#include <capsule/messages.hpp>

#include <chrono>
#include <ostream>

namespace capsule {

void write_header(std::ostream& out);

/// `received` is when the increment was there, on the PC's steady clock.
void write_row(std::ostream& out, const Increment& increment,
               std::chrono::steady_clock::time_point received);

}  // namespace capsule
