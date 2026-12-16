#include <cstring>
#include <utility>

#include "render_test_fixture.h"

using namespace spark;

namespace {

struct DrawTrace
{
    struct Draw
    {
        VkBuffer  indices;
        glm::mat4 model;
        uint32_t  count;
        uint32_t  firstIndex;
        int32_t   offset;
    };

    DrawTrace()
        : previousDraw(std::exchange(vkCmdDrawIndexed, RecordDraw))
        , previousIndex(std::exchange(vkCmdBindIndexBuffer, RecordIndex))
        , previousPush(std::exchange(vkCmdPushConstants, RecordModel))
        , previousSet(std::exchange(vkCmdBindDescriptorSets, RecordSet))
    {
        active = this;
    }

    ~DrawTrace()
    {
        vkCmdDrawIndexed        = previousDraw;
        vkCmdBindIndexBuffer    = previousIndex;
        vkCmdPushConstants      = previousPush;
        vkCmdBindDescriptorSets = previousSet;
        active                  = nullptr;
    }

    static VKAPI_ATTR void VKAPI_CALL RecordDraw(VkCommandBuffer cmd, uint32_t count, uint32_t instances, uint32_t first, int32_t offset, uint32_t firstInstance)
    {
        active->draws.push_back({active->indices, active->model, count, first, offset});
        active->previousDraw(cmd, count, instances, first, offset, firstInstance);
    }

    static VKAPI_ATTR void VKAPI_CALL RecordIndex(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset, VkIndexType type)
    {
        active->indices = buffer;
        active->previousIndex(cmd, buffer, offset, type);
    }

    static VKAPI_ATTR void VKAPI_CALL
    RecordModel(VkCommandBuffer cmd, VkPipelineLayout layout, VkShaderStageFlags stages, uint32_t offset, uint32_t size, const void* bytes)
    {
        if(offset == 0 && size == sizeof(glm::mat4))
            std::memcpy(&active->model, bytes, size);
        active->previousPush(cmd, layout, stages, offset, size, bytes);
    }

    static VKAPI_ATTR void VKAPI_CALL RecordSet(VkCommandBuffer        cmd,
                                                VkPipelineBindPoint    point,
                                                VkPipelineLayout       layout,
                                                uint32_t               first,
                                                uint32_t               count,
                                                const VkDescriptorSet* sets,
                                                uint32_t               dynamicCount,
                                                const uint32_t*        offsets)
    {
        if(first == 0 && count == 1)
            active->cameraSets.push_back(sets[0]);
        active->previousSet(cmd, point, layout, first, count, sets, dynamicCount, offsets);
    }

    static inline DrawTrace*     active = nullptr;
    PFN_vkCmdDrawIndexed         previousDraw;
    PFN_vkCmdBindIndexBuffer     previousIndex;
    PFN_vkCmdPushConstants       previousPush;
    PFN_vkCmdBindDescriptorSets  previousSet;
    VkBuffer                     indices = VK_NULL_HANDLE;
    glm::mat4                    model{1.f};
    std::vector<Draw>            draws;
    std::vector<VkDescriptorSet> cameraSets;
};

struct FailUploadSubmit
{
    FailUploadSubmit()
        : previous(std::exchange(vkQueueSubmit, Fail))
    {
    }
    ~FailUploadSubmit() { vkQueueSubmit = previous; }

    static VKAPI_ATTR VkResult VKAPI_CALL Fail(VkQueue, uint32_t, const VkSubmitInfo*, VkFence)
    {
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    PFN_vkQueueSubmit previous;
};

struct FailUploadWait
{
    FailUploadWait()
        : previous(std::exchange(vkWaitForFences, Fail))
    {
    }
    ~FailUploadWait() { vkWaitForFences = previous; }

    static VKAPI_ATTR VkResult VKAPI_CALL Fail(VkDevice, uint32_t, const VkFence*, VkBool32, uint64_t)
    {
        return VK_TIMEOUT;
    }
    PFN_vkWaitForFences previous;
};

struct FailPipelineLayout
{
    FailPipelineLayout()
        : previous(std::exchange(vkCreatePipelineLayout, Fail))
    {
    }
    ~FailPipelineLayout() { vkCreatePipelineLayout = previous; }

    static VKAPI_ATTR VkResult VKAPI_CALL Fail(VkDevice, const VkPipelineLayoutCreateInfo*, const VkAllocationCallbacks*, VkPipelineLayout*)
    {
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    PFN_vkCreatePipelineLayout previous;
};

}  // namespace

TEST_CASE("Renderer records the scene query directly with frame-local descriptors", "[renderer][vulkan]")
{
    test::RenderFixture fixture;
    REQUIRE(fixture.renderer.Init(fixture.device));
    CHECK(fixture.renderer.Init(fixture.device));
    DrawTrace trace;
    fixture.BeginFrame();

    auto       cmd   = fixture.BeginDraw();
    const bool empty = fixture.renderer.Render(*cmd, fixture.pass, fixture.scene, {});
    cmd->EndRenderPass();
    REQUIRE(empty);
    CHECK(trace.draws.empty());
    fixture.Finish(cmd);

    fixture.BeginFrame();
    const auto shared                    = fixture.MakeTriangle();
    const auto first                     = fixture.scene.CreateNode();
    auto       second                    = fixture.scene.CreateNode();
    second->GetTransform().translation.x = 0.25f;
    fixture.AddEntity(first, shared);
    fixture.AddEntity(first, shared);
    fixture.AddEntity(second, shared);

    auto root   = fixture.scene.GetRootNode();
    auto branch = fixture.scene.CreateNode();
    auto hidden = fixture.scene.CreateNode(branch.Get());
    fixture.AddEntity(hidden, shared);
    CHECK(root->RemoveChild(branch.Get()) == branch);
    fixture.scene.CreateEntity().set<render::MeshComponent>({shared});
    fixture.scene.CreateEntity().set<scene::NodeComponent>({first});

    fixture.scene.UpdateTransforms();
    cmd                   = fixture.BeginDraw();
    const bool sharedDraw = fixture.renderer.Render(*cmd, fixture.pass, fixture.scene, {});
    CHECK_FALSE(fixture.renderer.Render(*cmd, fixture.pass, fixture.scene, {}));
    cmd->EndRenderPass();
    REQUIRE(sharedDraw);
    fixture.Finish(cmd);
    REQUIRE(trace.draws.size() == 3);
    unsigned atOrigin   = 0;
    unsigned translated = 0;
    for(const auto& draw : trace.draws)
    {
        CHECK(draw.indices == shared->GetIndexBuffer().GetBuffer());
        CHECK(draw.count == 3);
        atOrigin += draw.model == glm::mat4(1.f);
        translated += draw.model == second->GetWorldTransform();
    }
    CHECK(atOrigin == 2);
    CHECK(translated == 1);

    fixture.BeginFrame();
    constexpr std::array<uint32_t, 6> indices{0, 1, 2, 1, 2, 3};
    constexpr std::array              segments{render::SubMesh{0, 3, 0, 4}, render::SubMesh{3, 3, -1, 7}};
    auto                              multi = fixture.renderer.CreateMesh({fixture.vertices, indices, segments});
    REQUIRE(multi);
    fixture.meshes.push_back(multi);
    fixture.AddEntity(second, multi);
    REQUIRE(root->AddChild(branch));
    fixture.scene.UpdateTransforms();

    for(uint32_t frame = 0; frame < 2 * fixture.device.GetFrameContextCount() + 1; ++frame)
    {
        if(frame > 0)
            fixture.BeginFrame();
        trace.draws.clear();
        cmd                 = fixture.BeginDraw();
        const bool rendered = fixture.renderer.Render(*cmd, fixture.pass, fixture.scene, {});
        cmd->EndRenderPass();
        REQUIRE(rendered);
        fixture.Finish(cmd);
        REQUIRE(trace.draws.size() == 6);

        std::vector<DrawTrace::Draw> multiDraws;
        for(const auto& draw : trace.draws)
            if(draw.indices == multi->GetIndexBuffer().GetBuffer())
                multiDraws.push_back(draw);
        REQUIRE(multiDraws.size() == 2);
        CHECK(multiDraws[0].firstIndex == 0);
        CHECK(multiDraws[0].count == 3);
        CHECK(multiDraws[0].offset == 0);
        CHECK(multiDraws[1].firstIndex == 3);
        CHECK(multiDraws[1].count == 3);
        CHECK(multiDraws[1].offset == -1);
    }
    const auto slots = fixture.device.GetFrameContextCount();
    REQUIRE(trace.cameraSets.size() > slots);
    CHECK(trace.cameraSets[0] != trace.cameraSets[1]);
    for(size_t i = slots; i < trace.cameraSets.size(); ++i)
        CHECK(trace.cameraSets[i] == trace.cameraSets[i % slots]);
}

TEST_CASE("Renderer rejects invalid matching components before frame submission", "[renderer][vulkan]")
{
    scene::Scene        foreign;
    test::RenderFixture fixture;
    REQUIRE(fixture.renderer.Init(fixture.device));
    fixture.BeginFrame();
    auto mesh = fixture.MakeTriangle();
    SECTION("empty mesh")
    {
        fixture.AddEntity(fixture.scene.GetRootNode(), {});
    }
    SECTION("empty node")
    {
        fixture.AddEntity({}, mesh);
    }
    SECTION("foreign node")
    {
        fixture.AddEntity(foreign.GetRootNode(), mesh);
    }

    DrawTrace  trace;
    auto       cmd      = fixture.BeginDraw();
    const bool rendered = fixture.renderer.Render(*cmd, fixture.pass, fixture.scene, {});
    cmd->EndRenderPass();
    CHECK_FALSE(rendered);
    CHECK(trace.draws.empty());
}

TEST_CASE("Renderer initialization and upload failures leave teardown safe", "[renderer][vulkan]")
{
    test::RenderFixture fixture;
    SECTION("initialization can be retried")
    {
        fixture.files.missing = true;
        CHECK_FALSE(fixture.renderer.Init(fixture.device));
        fixture.files.missing = false;
        {
            FailPipelineLayout fail;
            CHECK_FALSE(fixture.renderer.Init(fixture.device));
        }
        REQUIRE(fixture.renderer.Init(fixture.device));
    }
    SECTION("queued upload failure ends the frame without flushing residual work")
    {
        REQUIRE(fixture.renderer.Init(fixture.device));
        fixture.BeginFrame();
        {
            FailUploadSubmit fail;
            CHECK_FALSE(fixture.renderer.CreateMesh({fixture.vertices, fixture.triangle, {}}));
        }
        CHECK_FALSE(fixture.renderer.CreateMesh({fixture.vertices, fixture.triangle, {}}));
    }
    SECTION("failed wait defers cleanup of submitted geometry")
    {
        REQUIRE(fixture.renderer.Init(fixture.device));
        fixture.BeginFrame();
        {
            FailUploadWait fail;
            CHECK_FALSE(fixture.renderer.CreateMesh({fixture.vertices, fixture.triangle, {}}));
        }
        CHECK_FALSE(fixture.renderer.CreateMesh({fixture.vertices, fixture.triangle, {}}));
    }
}
