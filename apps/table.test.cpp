#include "table.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <sstream>

using namespace capsule;
using namespace std::chrono_literals;

TEST(Table, HasEveryNumberOfAnIncrement) {
    const Increment increment{.end = ChipTime(1s),
                              .duration = 2500us,
                              .clipped = 0b100010,
                              .angle = {0.1F, -2e-5F, 3},
                              .velocity = {4, 0.5F, -0.024530543F},
                              .temperature = 25.25F};
    std::ostringstream out;
    write_row(out, increment, std::chrono::steady_clock::time_point(7s + 1ns));
    EXPECT_EQ(out.str(),
              "1000000000,7000000001,2500000,0.1,-2e-05,3,4,0.5,-0.024530543,34,298.40\n");
}

TEST(Table, HasANameForEachColumn) {
    std::ostringstream header, row;
    write_header(header);
    write_row(row, {}, {});
    EXPECT_EQ(std::ranges::count(header.str(), ','), std::ranges::count(row.str(), ','));
}
