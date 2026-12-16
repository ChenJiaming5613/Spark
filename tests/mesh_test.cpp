#include "render_test_fixture.h"

using namespace spark;

TEST_CASE("Mesh uploads immutable geometry and preserves explicit draw segments", "[mesh][vulkan]")
{
    test::RenderFixture fixture;
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    fixture.BeginFrame();
    auto mesh = fixture.MakeTriangle();
    REQUIRE(mesh->GetSubMeshes().size() == 1);
    CHECK(mesh->GetSubMeshes()[0].indexCount == 3);
    CHECK(mesh->GetIndexType() == VK_INDEX_TYPE_UINT32);
    CHECK(mesh->GetVertexBuffer().IsValid());
    CHECK(mesh->GetIndexBuffer().IsValid());
    CHECK(mesh->GetVertexBuffer().GetSize() == sizeof(fixture.vertices));
    CHECK(mesh->GetIndexBuffer().GetSize() == sizeof(fixture.triangle));

    constexpr std::array<uint32_t, 6> indices{0, 1, 2, 1, 2, 3};
    constexpr std::array              segments{render::SubMesh{0, 3, 0, 4}, render::SubMesh{3, 3, -1, 7}};
    auto                              multi = fixture.renderSystem.CreateMesh({fixture.vertices, indices, segments});
    REQUIRE(multi);
    REQUIRE(multi->GetSubMeshes().size() == 2);
    CHECK(multi->GetSubMeshes()[1].firstIndex == 3);
    CHECK(multi->GetSubMeshes()[1].indexCount == 3);
    CHECK(multi->GetSubMeshes()[1].vertexOffset == -1);
    CHECK(multi->GetSubMeshes()[1].materialSlot == 7);
    auto retained = std::move(multi);
    auto copy     = retained;
    retained.Reset();
    CHECK(copy->GetIndexBuffer().IsValid());
}

TEST_CASE("Mesh rejects invalid geometry before submitting upload work", "[mesh][vulkan]")
{
    test::RenderFixture fixture;
    CHECK_FALSE(fixture.renderSystem.CreateMesh({fixture.vertices, fixture.triangle, {}}));
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    fixture.BeginFrame();
    CHECK_FALSE(fixture.renderSystem.CreateMesh({{}, fixture.triangle, {}}));
    CHECK_FALSE(fixture.renderSystem.CreateMesh({fixture.vertices, {}, {}}));
    constexpr std::array<uint32_t, 3> outOfBounds{0, 1, 3};
    CHECK_FALSE(fixture.renderSystem.CreateMesh({fixture.vertices, outOfBounds, {}}));

    constexpr std::array invalidSegments{
        render::SubMesh{0, 3, -1, 0}, render::SubMesh{UINT32_MAX, 3, 0, 0}, render::SubMesh{1, UINT32_MAX, 0, 0},
        render::SubMesh{0, 0, 0, 0},  render::SubMesh{0, 2, 0, 0},
    };
    for(const auto& segment : invalidSegments)
        CHECK_FALSE(fixture.renderSystem.CreateMesh({fixture.vertices, fixture.triangle, std::span{&segment, 1}}));
    CHECK(fixture.MakeTriangle());
}
