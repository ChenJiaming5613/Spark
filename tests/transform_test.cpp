#include <array>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "math/math.h"
#include "scene/scene_components.h"

using namespace spark;
using spark::scene::TransformComponent;

TEST_CASE("Local transforms use translation, rotation and scale in column-vector order", "[scene]")
{
    const auto quarterTurn = math::angleAxis(math::radians(90.f), math::vec3(0.f, 0.f, 1.f));
    CHECK(spark::scene::CalcTRSMatrix(TransformComponent{}) == math::mat4(1.f));

    struct Case
    {
        TransformComponent transform;
        math::vec4         point;
        math::vec4         expected;
    };

    const std::array cases{
        Case{{.translation = {1, 2, 3}}, {0, 0, 0, 1}, {1, 2, 3, 1}},
        Case{{.rotation = quarterTurn}, {1, 0, 0, 1}, {0, 1, 0, 1}},
        Case{{.scale = math::vec3(2)}, {1, 1, 1, 1}, {2, 2, 2, 1}},
        Case{{.scale = {2, 3, 4}}, {1, 1, 1, 1}, {2, 3, 4, 1}},
        Case{{{3, 0, 0}, quarterTurn, {2, 1, 1}}, {1, 0, 0, 1}, {3, 2, 0, 1}},
        Case{{.scale = {-1, 1, 1}}, {1, 1, 1, 1}, {-1, 1, 1, 1}},
    };
    for(const auto& test : cases)
    {
        const auto point = spark::scene::CalcTRSMatrix(test.transform) * test.point;
        for(int i = 0; i < 4; ++i)
            CHECK(point[i] == Catch::Approx(test.expected[i]).margin(1e-5));
    }

    const auto world = spark::scene::CalcTRSMatrix(TransformComponent{.rotation = quarterTurn})
                       * spark::scene::CalcTRSMatrix(TransformComponent{.translation = {2, 0, 0}});
    CHECK(world[3].x == Catch::Approx(0).margin(1e-5));
    CHECK(world[3].y == Catch::Approx(2));
}
