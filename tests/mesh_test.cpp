#include "render_test_fixture.h"

using namespace spark;

TEST_CASE("Geometry uploads immutable vertex and index buffers", "[mesh][vulkan]")
{
    test::RenderFixture fixture;
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    fixture.BeginFrame();
    auto mesh = fixture.MakeTriangle();
    CHECK(mesh->GetIndexType() == VK_INDEX_TYPE_UINT32);
    CHECK(mesh->GetVertexBuffer().IsValid());
    CHECK(mesh->GetIndexBuffer().IsValid());
    CHECK(mesh->GetVertexBuffer().GetSize() == sizeof(fixture.vertices));
    CHECK(mesh->GetIndexBuffer().GetSize() == sizeof(fixture.triangle));

    constexpr std::array<uint32_t, 6> indices{0, 1, 2, 1, 2, 3};
    auto                              multi = fixture.renderSystem.CreateGeometry({fixture.vertices, indices});
    REQUIRE(multi);
    CHECK(multi->GetIndexBuffer().GetSize() == sizeof(indices));
    auto retained = std::move(multi);
    auto copy     = retained;
    retained.Reset();
    CHECK(copy->GetIndexBuffer().IsValid());
}

TEST_CASE("Mesh rejects invalid geometry before submitting upload work", "[mesh][vulkan]")
{
    test::RenderFixture fixture;
    CHECK_FALSE(fixture.renderSystem.CreateGeometry({fixture.vertices, fixture.triangle}));
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    fixture.BeginFrame();
    CHECK_FALSE(fixture.renderSystem.CreateGeometry({{}, fixture.triangle}));
    CHECK_FALSE(fixture.renderSystem.CreateGeometry({fixture.vertices, {}}));
    CHECK(fixture.MakeTriangle());
}
