#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "utils/frame_clock.h"

using spark::utils::FrameClock;

TEST_CASE("fixed frame clock is deterministic", "[utils][clock]")
{
    FrameClock clock(true);
    const auto first = clock.Next();
    CHECK(first.first == 0.0);
    CHECK(first.second == 0.0);

    const auto second = clock.Next();
    CHECK(second.first == Catch::Approx(1.0 / 60.0));
    CHECK(second.second == Catch::Approx(1.0 / 60.0));

    const auto third = clock.Next();
    CHECK(third.first == Catch::Approx(1.0 / 60.0));
    CHECK(third.second == Catch::Approx(2.0 / 60.0));
}

TEST_CASE("wall clock frame time is non-negative", "[utils][clock]")
{
    FrameClock clock(false);
    const auto first  = clock.Next();
    const auto second = clock.Next();
    CHECK(first.first >= 0.0);
    CHECK(first.second >= 0.0);
    CHECK(second.first >= 0.0);
    CHECK(second.second >= first.second);
}
