#include "render_test_fixture.h"

using namespace spark;

TEST_CASE("Geometry uploads immutable SoA vertex and index buffers", "[mesh][vulkan]")
{
    test::RenderFixture fixture;
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    fixture.BeginFrame();
    auto mesh = fixture.MakeTriangle();
    CHECK(mesh->GetIndexType() == VK_INDEX_TYPE_UINT32);
    CHECK(mesh->GetVertexBuffer().IsValid());
    CHECK(mesh->GetIndexBuffer().IsValid());
    CHECK(mesh->HasAttribute(render::VertexAttribute::Position));
    CHECK_FALSE(mesh->HasAttribute(render::VertexAttribute::Normal));
    CHECK_FALSE(mesh->HasAttribute(render::VertexAttribute::Color));
    CHECK(mesh->GetAttributeOffset(render::VertexAttribute::Position) == 0);
    CHECK(mesh->GetVertexBuffer().GetSize() == sizeof(fixture.positions));
    CHECK(mesh->GetIndexBuffer().GetSize() == sizeof(fixture.triangle));

    constexpr std::array<math::vec4, 3> colors{{{1, 0, 0, 1}, {0, 1, 0, 1}, {0, 0, 1, 1}}};
    constexpr std::array<uint32_t, 6>   indices{0, 1, 2, 1, 2, 3};
    auto multi = fixture.renderSystem.CreateGeometry({.positions = fixture.positions, .colors = colors, .indices = indices});
    REQUIRE(multi);
    CHECK(multi->HasAttribute(render::VertexAttribute::Position));
    CHECK(multi->HasAttribute(render::VertexAttribute::Color));
    CHECK_FALSE(multi->HasAttribute(render::VertexAttribute::Tangent));
    // 3 * sizeof(vec3) = 36 bytes -> aligned up to 48 bytes for the next stream.
    CHECK(multi->GetAttributeOffset(render::VertexAttribute::Color) == 48);
    CHECK(multi->GetVertexBuffer().GetSize() == 48 + sizeof(colors));
    CHECK(multi->GetIndexBuffer().GetSize() == sizeof(indices));
    auto retained = std::move(multi);
    auto copy     = retained;
    retained.Reset();
    CHECK(copy->GetIndexBuffer().IsValid());
}

TEST_CASE("Mesh rejects invalid geometry before submitting upload work", "[mesh][vulkan]")
{
    test::RenderFixture fixture;
    CHECK_FALSE(fixture.renderSystem.CreateGeometry({.positions = fixture.positions, .indices = fixture.triangle}));
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    fixture.BeginFrame();
    CHECK_FALSE(fixture.renderSystem.CreateGeometry({.indices = fixture.triangle}));
    CHECK_FALSE(fixture.renderSystem.CreateGeometry({.positions = fixture.positions}));
    constexpr std::array<math::vec4, 2> mismatchedColors{{{1, 1, 1, 1}, {1, 1, 1, 1}}};
    CHECK_FALSE(fixture.renderSystem.CreateGeometry(
        {.positions = fixture.positions, .colors = mismatchedColors, .indices = fixture.triangle}));
    CHECK(fixture.MakeTriangle());
}
