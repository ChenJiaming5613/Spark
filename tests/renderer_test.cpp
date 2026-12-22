#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "render_test_fixture.h"
#include "render/bc7_decoder.h"
#include "math/math.h"
#include "rhi/graphics_pipeline.h"
#include "asset/gltf_importer.h"
#include "asset_test_files.h"
#include "scene/scene_system.h"

using namespace spark;

namespace {

struct DrawTrace
{
    struct Draw
    {
        VkBuffer   vertices;
        VkBuffer   indices;
        math::mat4 model;
        uint32_t   count;
        uint32_t   firstIndex;
        int32_t    offset;
    };

    DrawTrace()
        : previousDraw(std::exchange(vkCmdDrawIndexed, RecordDraw))
        , previousVertex(std::exchange(vkCmdBindVertexBuffers, RecordVertex))
        , previousIndex(std::exchange(vkCmdBindIndexBuffer, RecordIndex))
        , previousPush(std::exchange(vkCmdPushConstants, RecordModel))
        , previousSet(std::exchange(vkCmdBindDescriptorSets, RecordSet))
        , previousUpdate(std::exchange(vkUpdateDescriptorSets, RecordUpdate))
    {
        active = this;
    }

    ~DrawTrace()
    {
        vkCmdDrawIndexed        = previousDraw;
        vkCmdBindVertexBuffers  = previousVertex;
        vkCmdBindIndexBuffer    = previousIndex;
        vkCmdPushConstants      = previousPush;
        vkCmdBindDescriptorSets = previousSet;
        vkUpdateDescriptorSets  = previousUpdate;
        active                  = nullptr;
    }

    static VKAPI_ATTR void VKAPI_CALL RecordDraw(VkCommandBuffer cmd, uint32_t count, uint32_t instances, uint32_t first, int32_t offset, uint32_t firstInstance)
    {
        active->draws.push_back({active->vertices, active->indices, active->model, count, first, offset});
        active->previousDraw(cmd, count, instances, first, offset, firstInstance);
    }

    static VKAPI_ATTR void VKAPI_CALL
    RecordVertex(VkCommandBuffer cmd, uint32_t first, uint32_t count, const VkBuffer* buffers, const VkDeviceSize* offsets)
    {
        if(first == 0 && count)
            active->vertices = buffers[0];
        active->previousVertex(cmd, first, count, buffers, offsets);
    }

    static VKAPI_ATTR void VKAPI_CALL RecordIndex(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset, VkIndexType type)
    {
        active->indices = buffer;
        active->previousIndex(cmd, buffer, offset, type);
    }

    static VKAPI_ATTR void VKAPI_CALL
    RecordModel(VkCommandBuffer cmd, VkPipelineLayout layout, VkShaderStageFlags stages, uint32_t offset, uint32_t size, const void* bytes)
    {
        if(offset == 0 && size == sizeof(math::mat4))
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
        {
            active->cameraSets.push_back(sets[0]);
            active->materialOffsets.push_back(dynamicCount == 1 ? offsets[0] : UINT32_MAX);
        }
        active->previousSet(cmd, point, layout, first, count, sets, dynamicCount, offsets);
    }

    static VKAPI_ATTR void VKAPI_CALL RecordUpdate(VkDevice                    device,
                                                   uint32_t                    count,
                                                   const VkWriteDescriptorSet* writes,
                                                   uint32_t                    copyCount,
                                                   const VkCopyDescriptorSet*  copies)
    {
        for(uint32_t i = 0; i < count; ++i)
            if(writes[i].descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC)
                active->materialRanges.push_back({writes[i].dstSet, writes[i].dstBinding, writes[i].pBufferInfo[0]});
        active->previousUpdate(device, count, writes, copyCount, copies);
    }

    struct MaterialRange
    {
        VkDescriptorSet        set;
        uint32_t               binding;
        VkDescriptorBufferInfo buffer;
    };

    static inline DrawTrace*     active = nullptr;
    PFN_vkCmdDrawIndexed         previousDraw;
    PFN_vkCmdBindVertexBuffers   previousVertex;
    PFN_vkCmdBindIndexBuffer     previousIndex;
    PFN_vkCmdPushConstants       previousPush;
    PFN_vkCmdBindDescriptorSets  previousSet;
    VkBuffer                     vertices = VK_NULL_HANDLE;
    VkBuffer                     indices  = VK_NULL_HANDLE;
    math::mat4                   model{1.f};
    std::vector<Draw>            draws;
    std::vector<VkDescriptorSet> cameraSets;
    std::vector<uint32_t>        materialOffsets;
    PFN_vkUpdateDescriptorSets   previousUpdate;
    std::vector<MaterialRange>   materialRanges;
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

struct BlitAndSamplerTrace
{
    BlitAndSamplerTrace()
        : previousBlit(std::exchange(vkCmdBlitImage, RecordBlit))
        , previousCreateSampler(std::exchange(vkCreateSampler, RecordCreateSampler))
    {
        active = this;
    }
    ~BlitAndSamplerTrace()
    {
        vkCmdBlitImage  = previousBlit;
        vkCreateSampler = previousCreateSampler;
        active          = nullptr;
    }

    static VKAPI_ATTR void VKAPI_CALL RecordBlit(VkCommandBuffer    cmd,
                                                 VkImage            src,
                                                 VkImageLayout      srcLayout,
                                                 VkImage            dst,
                                                 VkImageLayout      dstLayout,
                                                 uint32_t           regionCount,
                                                 const VkImageBlit* regions,
                                                 VkFilter           filter)
    {
        active->blitCount += regionCount;
        active->previousBlit(cmd, src, srcLayout, dst, dstLayout, regionCount, regions, filter);
    }

    static VKAPI_ATTR VkResult VKAPI_CALL RecordCreateSampler(VkDevice                     device,
                                                              const VkSamplerCreateInfo*   info,
                                                              const VkAllocationCallbacks* alloc,
                                                              VkSampler*                   sampler)
    {
        active->createdSamplers.push_back(*info);
        return active->previousCreateSampler(device, info, alloc, sampler);
    }

    static inline BlitAndSamplerTrace* active = nullptr;
    PFN_vkCmdBlitImage                 previousBlit;
    PFN_vkCreateSampler                previousCreateSampler;
    uint32_t                           blitCount = 0;
    std::vector<VkSamplerCreateInfo>   createdSamplers;
};

}  // namespace

TEST_CASE("RenderSystem records the scene query directly with frame-local descriptors", "[renderer][vulkan]")
{
    test::RenderFixture fixture;
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    CHECK(fixture.renderSystem.Init(fixture.device));
    DrawTrace trace;
    fixture.BeginFrame();

    const bool empty = fixture.renderSystem.Render({});
    REQUIRE(empty);
    CHECK(trace.draws.empty());
    fixture.Finish();

    fixture.BeginFrame();
    const auto                        shared = fixture.AddTriangle();
    constexpr std::array<uint32_t, 6> indices{0, 1, 2, 1, 2, 3};
    const auto                        geometry = fixture.resourceStorage.AddGeometry({
        .name      = "multi",
        .positions = {fixture.positions.begin(), fixture.positions.end()},
        .indices   = {indices.begin(), indices.end()},
    });
    const auto                        multi    = fixture.resourceStorage.AddMesh({"a", geometry, 0, 3});
    const auto                        other    = fixture.resourceStorage.AddMesh({"b", geometry, 3, 3, -1});
    REQUIRE(other.IsValid());
    REQUIRE(multi.IsValid());
    REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
    auto first                                                = fixture.scene.CreateEntity();
    auto second                                               = fixture.scene.CreateEntity();
    second.get_mut<scene::TransformComponent>().translation.x = 0.25f;
    first.set(scene::StaticMeshComponent{shared});
    fixture.scene.CreateEntity().set(scene::StaticMeshComponent{shared});
    second.set(scene::StaticMeshComponent{shared});
    auto branch = fixture.scene.CreateEntity();
    fixture.scene.CreateEntity(branch).set(scene::StaticMeshComponent{shared});
    REQUIRE(fixture.scene.DestroyEntity(branch));
    REQUIRE(fixture.scene.CreateEntity());

    fixture.scene.UpdateTransforms();
    const bool sharedDraw = fixture.renderSystem.Render({});
    CHECK_FALSE(fixture.renderSystem.Render({}));
    REQUIRE(sharedDraw);
    fixture.Finish();
    REQUIRE(trace.draws.size() == 3);
    const auto sharedBuffer = trace.draws[0].indices;
    unsigned   atOrigin     = 0;
    unsigned   translated   = 0;
    for(const auto& draw : trace.draws)
    {
        CHECK(draw.indices == sharedBuffer);
        CHECK(draw.count == 3);
        atOrigin += draw.model == math::mat4(1.f);
        translated += draw.model == second.get<scene::WorldTransformComponent>().matrix;
    }
    CHECK(atOrigin == 2);
    CHECK(translated == 1);

    fixture.BeginFrame();
    trace.cameraSets.clear();
    REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
    fixture.scene.CreateEntity(second).set(scene::StaticMeshComponent{multi});
    fixture.scene.CreateEntity(second).set(scene::StaticMeshComponent{other});
    fixture.scene.CreateEntity().set(scene::StaticMeshComponent{shared});
    fixture.scene.UpdateTransforms();

    for(uint32_t frame = 0; frame < 2 * fixture.device.GetFrameContextCount() + 1; ++frame)
    {
        if(frame > 0)
            fixture.BeginFrame();
        trace.draws.clear();
        const bool rendered = fixture.renderSystem.Render({});
        REQUIRE(rendered);
        fixture.Finish();
        REQUIRE(trace.draws.size() == 6);

        std::vector<DrawTrace::Draw> multiDraws;
        for(const auto& draw : trace.draws)
            if(draw.indices != sharedBuffer)
                multiDraws.push_back(draw);
        REQUIRE(multiDraws.size() == 2);
        CHECK(multiDraws[0].indices == multiDraws[1].indices);
        CHECK(multiDraws[0].vertices == multiDraws[1].vertices);
        for(const auto& draw : trace.draws)
            if(draw.indices == sharedBuffer)
                CHECK(draw.vertices != multiDraws[0].vertices);
        if(multiDraws[0].firstIndex != 0)
            std::swap(multiDraws[0], multiDraws[1]);
        CHECK(multiDraws[0].firstIndex == 0);
        CHECK(multiDraws[0].count == 3);
        CHECK(multiDraws[0].offset == 0);
        CHECK(multiDraws[1].firstIndex == 3);
        CHECK(multiDraws[1].count == 3);
        CHECK(multiDraws[1].offset == -1);
    }
    const auto slots = fixture.device.GetFrameContextCount();
    REQUIRE(trace.cameraSets.size() == (2 * slots + 1) * 6);
    CHECK(trace.cameraSets[0] != trace.cameraSets[6]);
    for(size_t i = 0; i < trace.cameraSets.size(); ++i)
        CHECK(trace.cameraSets[i] == trace.cameraSets[(i / 6 % slots) * 6]);
}

TEST_CASE("RenderSystem rejects invalid matching components before frame submission", "[renderer][vulkan]")
{

    test::RenderFixture fixture;
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    fixture.BeginFrame();
    auto              mesh = fixture.AddTriangle();
    scene::MaterialID material;
    SECTION("nonexistent material")
    {
        REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
        material = {42};
    }
    SECTION("invalid index")
    {
        REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
        mesh = {};
    }

    SECTION("nonexistent mesh")
    {
        REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
        mesh.index = 1;
    }
    fixture.scene.CreateEntity().set(scene::StaticMeshComponent{mesh, material});
    fixture.scene.UpdateTransforms();
    DrawTrace  trace;
    const bool rendered = fixture.renderSystem.Render({});
    CHECK_FALSE(rendered);
    CHECK(trace.draws.empty());
}

TEST_CASE("RenderSystem initialization and upload failures leave teardown safe", "[renderer][vulkan]")
{
    test::RenderFixture fixture;
    SECTION("initialization can be retried")
    {
        REQUIRE(fixture.renderSystem.Init(fixture.device));
        fixture.BeginFrame();
        fixture.AddTriangle();
        fixture.files.missing = true;
        CHECK_FALSE(fixture.renderSystem.LoadScene(fixture.scene));
        fixture.files.missing = false;
        {
            FailPipelineLayout fail;
            CHECK_FALSE(fixture.renderSystem.LoadScene(fixture.scene));
        }
        REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
    }
    SECTION("queued upload failure ends the frame without flushing residual work")
    {
        REQUIRE(fixture.renderSystem.Init(fixture.device));
        fixture.BeginFrame();
        {
            FailUploadSubmit fail;
            fixture.AddTriangle();
            fixture.AddTriangle();
            CHECK_FALSE(fixture.renderSystem.LoadScene(fixture.scene));
        }
        CHECK_FALSE(fixture.renderSystem.CreateGeometry({.positions = fixture.positions, .indices = fixture.triangle}));
    }
    SECTION("failed wait defers cleanup of submitted geometry")
    {
        REQUIRE(fixture.renderSystem.Init(fixture.device));
        fixture.BeginFrame();
        {
            FailUploadWait fail;
            fixture.AddTriangle();
            fixture.AddTriangle();
            CHECK_FALSE(fixture.renderSystem.LoadScene(fixture.scene));
        }
        CHECK_FALSE(fixture.renderSystem.CreateGeometry({.positions = fixture.positions, .indices = fixture.triangle}));
    }
}

TEST_CASE("Two imported trees share one GPU geometry across frame slots", "[renderer][asset][vulkan]")
{
    scene::SceneSystem  system;
    auto*               s = system.CreateScene();
    test::RenderFixture fixture;
    flecs::entity       first, second;
    {
        asset::test::Files            files;
        asset::test::ScopedFileSystem scope(&files);
        files.AddPair();
        first  = asset::ImportGLTF(*s, "models/pair.gltf", {0});
        second = s->CloneEntity(first);
    }
    REQUIRE(first);
    REQUIRE(second);
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    DrawTrace trace;
    VkBuffer  sharedVertices = VK_NULL_HANDLE;
    VkBuffer  shared         = VK_NULL_HANDLE;
    for(int frame = 0; frame < 3; ++frame)
    {
        fixture.BeginFrame();
        if(frame == 0)
            REQUIRE(fixture.renderSystem.LoadScene(*s));
        else
        {
            FailUploadSubmit rejectUnexpectedUpload;
            REQUIRE(fixture.renderSystem.LoadScene(*s));
        }
        if(frame == 0)
            s->ReleaseCpuData();
        if(frame == 1)
            REQUIRE(s->DestroyEntity(first));
        s->UpdateTransforms();
        trace.draws.clear();
        render::RenderView view{};
        auto               recorded = fixture.renderSystem.Render(view);
        REQUIRE(recorded);
        fixture.Finish();
        REQUIRE(trace.draws.size() == (frame == 0 ? 8 : 4));
        if(frame == 0)
        {
            shared         = trace.draws.front().indices;
            sharedVertices = trace.draws.front().vertices;
            REQUIRE(sharedVertices != VK_NULL_HANDLE);
            REQUIRE(shared != VK_NULL_HANDLE);
        }
        size_t firstRange = 0;
        for(const auto& draw : trace.draws)
        {
            CHECK(draw.indices == shared);
            CHECK(draw.vertices == sharedVertices);
            CHECK(draw.count == 3);
            CHECK(draw.offset == int32_t(draw.firstIndex));
            CHECK((draw.firstIndex == 0 || draw.firstIndex == 3));
            firstRange += draw.firstIndex == 0;
        }
        CHECK(firstRange * 2 == trace.draws.size());
    }
}

namespace {
struct UploadTrace
{
    UploadTrace()
    {
        active = this;
        submit = std::exchange(vkQueueSubmit, Submit);
        wait   = std::exchange(vkWaitForFences, Wait);
    }
    ~UploadTrace()
    {
        vkQueueSubmit   = submit;
        vkWaitForFences = wait;
        active          = nullptr;
    }
    static VKAPI_ATTR VkResult VKAPI_CALL Submit(VkQueue q, uint32_t n, const VkSubmitInfo* infos, VkFence f)
    {
        ++active->submits;
        return active->submit(q, n, infos, f);
    }
    static VKAPI_ATTR VkResult VKAPI_CALL Wait(VkDevice d, uint32_t n, const VkFence* fences, VkBool32 all, uint64_t timeout)
    {
        ++active->waits;
        return active->wait(d, n, fences, all, timeout);
    }
    static inline UploadTrace* active = nullptr;
    PFN_vkQueueSubmit          submit;
    PFN_vkWaitForFences        wait;
    unsigned                   submits = 0, waits = 0;
};
}  // namespace

TEST_CASE("Resource preparation submits and waits once per nonempty batch", "[renderer][vulkan]")
{
    test::RenderFixture fixture;
    REQUIRE(fixture.renderSystem.Init(fixture.device));
    fixture.BeginFrame();
    UploadTrace trace;
    REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
    CHECK(trace.submits == 0);
    REQUIRE(fixture.renderSystem.UnloadScene());
    fixture.AddTriangle();
    fixture.AddTriangle();
    REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
    REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
    // Geometry batch, two one-time fallback textures, and one material buffer.
    CHECK(trace.submits == 4);
    CHECK(trace.waits == 4);
    REQUIRE(fixture.renderSystem.UnloadScene());
    fixture.AddTriangle();
    REQUIRE(fixture.renderSystem.LoadScene(fixture.scene));
    CHECK(trace.submits == 6);
    CHECK(trace.waits == 6);
}

TEST_CASE("PBR uses transformed normals and inherited directional light orientation", "[renderer][vulkan]")
{
    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));
    const auto mesh     = f.AddTriangle();
    const auto material = f.resourceStorage.AddMaterial({.metallicFactor = 0.F});
    auto       node     = f.scene.CreateEntity();
    node.set(scene::StaticMeshComponent{mesh, material});
    auto pivot = f.scene.CreateEntity();
    auto light = f.scene.CreateEntity(pivot);
    light.set(scene::DirectionalLightComponent{});
    auto capture = [&](math::vec3 scale, math::quat rotation) {
        f.BeginFrame();
        REQUIRE(f.renderSystem.LoadScene(f.scene));
        node.get_mut<scene::TransformComponent>().scale     = scale;
        pivot.get_mut<scene::TransformComponent>().rotation = rotation;
        f.scene.UpdateTransforms();
        REQUIRE(f.renderSystem.Render({.cameraPosition = {0, 10, 0}}));
        rhi::CapturedFrame frame;
        REQUIRE(f.device.EndOffscreenFrame(&frame));
        return std::to_integer<int>(frame.bytes.at(frame.height / 2 * frame.rowPitch + frame.width / 2 * 4));
    };
    const auto toward = math::angleAxis(-math::half_pi<float>(), math::vec3(1, 0, 0));
    const auto away   = math::conjugate(toward);
    const int  lit    = capture({1, 1, 1}, toward);
    CHECK(lit > 20);
    CHECK(capture({-1, 2, 1}, toward) == lit);
    CHECK(capture({1, 1, 1}, away) == 0);
}

TEST_CASE("Loading checks CPU data before switching GPU worlds", "[renderer][vulkan]")
{
    scene::Scene        other;
    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));
    f.BeginFrame();
    f.AddTriangle();
    REQUIRE(f.renderSystem.LoadScene(f.scene));
    REQUIRE(f.renderSystem.LoadScene(other));
    CHECK(f.renderSystem.GetLoadedScene() == &other);
    REQUIRE(f.renderSystem.LoadScene(f.scene));
    f.scene.ReleaseCpuData();
    REQUIRE(f.renderSystem.LoadScene(f.scene));
    REQUIRE(f.renderSystem.LoadScene(other));
    CHECK_FALSE(f.renderSystem.LoadScene(f.scene));
    CHECK(f.renderSystem.GetLoadedScene() == &other);
    REQUIRE(f.renderSystem.UnloadScene());
    REQUIRE(f.renderSystem.UnloadScene());
    CHECK_FALSE(f.renderSystem.GetLoadedScene());
}

TEST_CASE("Dynamic material ranges select per-draw emissive factors before display encoding", "[renderer][vulkan]")
{
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    SECTION("shader encodes UNORM backbuffer") {}
    SECTION("hardware encodes sRGB backbuffer")
    {
        format = VK_FORMAT_R8G8B8A8_SRGB;
    }
    test::RenderFixture f(format);
    REQUIRE(f.renderSystem.Init(f.device));
    f.BeginFrame();
    auto                left  = f.resourceStorage.AddMaterial({.name = "red", .emissiveFactor = {.25F, 0.F, 0.F}});
    auto                right = f.resourceStorage.AddMaterial({.name = "green", .emissiveFactor = {0.F, .25F, 0.F}});
    scene::GeometryData data;
    data.positions.assign(f.positions.begin(), f.positions.end());
    data.colors.assign(f.positions.size(), math::vec4(.5f));
    data.indices = {0, 1, 2};
    auto id      = f.resourceStorage.AddMesh({"triangle", f.resourceStorage.AddGeometry(std::move(data)), 0, 3});
    REQUIRE(id.IsValid());
    auto a = f.scene.CreateEntity();
    a.set(scene::StaticMeshComponent{id, left});
    a.get_mut<scene::TransformComponent>().translation.x = -.5f;
    DrawTrace trace;
    REQUIRE(f.renderSystem.LoadScene(f.scene));
    f.scene.ReleaseCpuData();
    auto b = f.scene.CloneEntity(a);
    REQUIRE(b);
    b.get_mut<scene::TransformComponent>().translation.x = .5f;
    b.set(scene::StaticMeshComponent{id, right});
    CHECK(a.get<scene::StaticMeshComponent>().material == left);
    auto c = f.scene.CloneEntity(a);
    REQUIRE(c);
    c.get_mut<scene::TransformComponent>().translation.x = 2.F;
    f.scene.UpdateTransforms();
    REQUIRE(f.renderSystem.Render({}));
    rhi::CapturedFrame frame;
    REQUIRE(f.device.EndOffscreenFrame(&frame));
    auto sample = [&](size_t x, size_t c) {
        return int(std::to_integer<uint8_t>(frame.bytes.at(frame.height / 2 * frame.rowPitch + x * 4 + c)));
    };
    REQUIRE(trace.cameraSets.size() == 3);
    REQUIRE(trace.draws.size() == 3);
    REQUIRE(trace.materialOffsets.size() == 3);
    REQUIRE(trace.materialRanges.size() == f.device.GetFrameContextCount());
    const auto selectedSet = trace.cameraSets.front();
    const auto selectedRange =
        std::ranges::find_if(trace.materialRanges, [=](const auto& range) { return range.set == selectedSet; });
    REQUIRE(selectedRange != trace.materialRanges.end());
    CHECK(selectedRange->binding == 2);
    CHECK(selectedRange->buffer.offset == 0);
    CHECK(selectedRange->buffer.range == 64);
    const auto alignment = f.device.GetMinStorageBufferOffsetAlignment();
    const auto stride    = (64 + alignment - 1) / alignment * alignment;
    for(size_t i = 0; i < trace.draws.size(); ++i)
    {
        CHECK(trace.cameraSets[i] == selectedSet);
        CHECK(trace.materialOffsets[i] == (trace.draws[i].model[3].x == .5F ? uint32_t(stride) : 0u));
    }
    CHECK(std::abs(sample(frame.width / 4, 0) - 137) <= 1);
    CHECK(sample(frame.width / 4, 1) == 0);
    CHECK(sample(3 * frame.width / 4, 0) == 0);
    CHECK(std::abs(sample(3 * frame.width / 4, 1) - 137) <= 1);
    CHECK(sample(frame.width / 4, 3) == 255);
}

TEST_CASE("Failed texture upload cannot publish a partial scene", "[renderer][vulkan]")
{
    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));
    f.BeginFrame();
    REQUIRE(f.resourceStorage.AddTexture({"unused", 1, 1, {0, 0, 0, 255}}).IsValid());
    FailUploadWait fail;
    CHECK_FALSE(f.renderSystem.LoadScene(f.scene));
    CHECK_FALSE(f.renderSystem.GetLoadedScene());
}

TEST_CASE("Production PBR shader matches glTF BRDF and neutral tone mapping reference values", "[renderer][vulkan]")
{
    test::RenderFixture f;
    f.BeginFrame();
    const auto read = [](const char* name) {
        std::ifstream stream(std::string(SPARK_TEST_PBR_SHADER_DIR) + name, std::ios::binary | std::ios::ate);
        REQUIRE(stream);
        const auto size = static_cast<size_t>(stream.tellg());
        REQUIRE(size % sizeof(uint32_t) == 0);
        std::vector<uint32_t> words(size / sizeof(uint32_t));
        stream.seekg(0);
        REQUIRE(stream.read(reinterpret_cast<char*>(words.data()), size));
        return words;
    };
    const auto  vs     = read("pbr_probe_VSMain.vert.spv");
    const auto  ps     = read("pbr_probe_PSMain.frag.spv");
    const auto* layout = f.device.RequestPipelineLayout({});
    REQUIRE(layout);
    constexpr VkVertexInputBindingDescription   binding{0, sizeof(math::vec2), VK_VERTEX_INPUT_RATE_VERTEX};
    constexpr VkVertexInputAttributeDescription attribute{0, 0, VK_FORMAT_R32G32_SFLOAT, 0};
    const auto pipeline = f.device.RequestGraphicsPipeline(f.pass, {.vertexSpirv      = vs,
                                                                    .fragmentSpirv    = ps,
                                                                    .vertexEntry      = "VSMain",
                                                                    .fragmentEntry    = "PSMain",
                                                                    .cullMode         = VK_CULL_MODE_NONE,
                                                                    .vertexBindings   = std::span{&binding, 1},
                                                                    .vertexAttributes = std::span{&attribute, 1},
                                                                    .pipelineLayout   = layout});
    REQUIRE(pipeline);
    constexpr std::array vertices{math::vec2(-1, -1), math::vec2(3, -1), math::vec2(-1, 3)};
    const auto           vertexBuffer =
        f.device.CreateBuffer({sizeof(vertices), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, rhi::BufferMemoryType::HostVisible});
    REQUIRE(vertexBuffer);
    REQUIRE(vertexBuffer->WriteHostData(0, std::as_bytes(std::span{vertices})));
    auto cmd = f.BeginDraw();
    cmd->BindGraphicsPipeline(*pipeline);
    cmd->SetViewportAndScissor(f.pass.renderArea);
    cmd->BindVertexBuffer(0, *vertexBuffer, 0);
    cmd->Draw(3);
    cmd->EndRenderPass();
    REQUIRE(f.device.Submit(cmd));
    rhi::CapturedFrame frame;
    REQUIRE(f.device.EndOffscreenFrame(&frame));
    const auto sample = [&](size_t column) {
        const size_t offset    = frame.rowPitch * (frame.height / 2) + (column * 4 + 2) * 4;
        const auto   component = [&](size_t c) { return std::to_integer<uint32_t>(frame.bytes.at(offset + c)); };
        return double((component(0) << 16) | (component(1) << 8) | component(2)) / 16777215.0;
    };
    constexpr std::array expected{0.24764509,  0.12541410, 0.06429860, 0.15565353,  0.07862254,  0.04010705,
                                  0.06366198,  0.03183099, 0.01591549, 0.917662935, 0.976393443, 0.315417875,
                                  0.239151463, 0.075625,   0.025625,   0.005625};
    REQUIRE(frame.width >= expected.size() * 4);
    for(size_t i = 0; i < expected.size(); ++i)
    {
        CAPTURE(i);
        CHECK(std::abs(sample(i) - expected[i]) <= 1e-5);
    }
}

TEST_CASE("Forward PBR checks directional light capacity before recording draws", "[renderer][vulkan]")
{
    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));
    const auto mesh = f.AddTriangle();
    f.scene.CreateEntity().set(scene::StaticMeshComponent{mesh});
    uint32_t count = 16;
    SECTION("one light")
    {
        count = 1;
    }
    SECTION("maximum count") {}
    SECTION("over capacity")
    {
        count = 17;
    }
    for(uint32_t i = 0; i < count; ++i)
        f.scene.CreateEntity().set(scene::DirectionalLightComponent{});
    f.scene.UpdateTransforms();
    f.BeginFrame();
    REQUIRE(f.renderSystem.LoadScene(f.scene));
    DrawTrace trace;
    CHECK(f.renderSystem.Render({}) == (count <= 16));
    CHECK(trace.draws.size() == (count <= 16 ? 1 : 0));
    if(count <= 16)
        f.Finish();
}

TEST_CASE("RenderSystem generates mipmaps across shared textures and caches samplers", "[renderer][vulkan]")
{
    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));
    const auto mesh = f.AddTriangle();

    const std::vector<uint8_t> pixels(4 * 4 * 4, 255);
    // sharedTex is used by matA (mipmapped) and matB (no mipmaps): must generate mipmaps once and upload one GPU image.
    const auto sharedTex = f.resourceStorage.AddTexture({
        .name       = "shared",
        .width      = 4,
        .height     = 4,
        .pixels     = pixels,
        .colorSpace = scene::TextureColorSpace::SRGB,
    });
    // noMipTex is only used with mipmapMode = None: must not generate mipmaps.
    const auto noMipTex     = f.resourceStorage.AddTexture({
        .name       = "no_mip",
        .width      = 4,
        .height     = 4,
        .pixels     = pixels,
        .colorSpace = scene::TextureColorSpace::SRGB,
    });
    const auto mipSampler   = f.resourceStorage.AddSampler({
        .name       = "trilinear_clamp_mirrored",
        .magFilter  = scene::TextureFilter::Linear,
        .minFilter  = scene::TextureFilter::Linear,
        .mipmapMode = scene::TextureMipmapMode::Linear,
        .wrapU      = scene::TextureWrapMode::ClampToEdge,
        .wrapV      = scene::TextureWrapMode::MirroredRepeat,
    });
    const auto noMipSampler = f.resourceStorage.AddSampler({
        .name       = "nearest_repeat",
        .magFilter  = scene::TextureFilter::Nearest,
        .minFilter  = scene::TextureFilter::Nearest,
        .mipmapMode = scene::TextureMipmapMode::None,
        .wrapU      = scene::TextureWrapMode::Repeat,
        .wrapV      = scene::TextureWrapMode::Repeat,
    });
    REQUIRE(sharedTex.IsValid());
    REQUIRE(noMipTex.IsValid());
    REQUIRE(mipSampler.IsValid());
    REQUIRE(noMipSampler.IsValid());

    const auto matA = f.resourceStorage.AddMaterial({
        .name             = "A",
        .baseColorTexture = sharedTex,
        .emissiveTexture  = sharedTex,
        .baseColorSampler = mipSampler,
        .emissiveSampler  = mipSampler,
    });
    const auto matB = f.resourceStorage.AddMaterial({
        .name             = "B",
        .baseColorTexture = sharedTex,
        .emissiveTexture  = noMipTex,
        .baseColorSampler = noMipSampler,
        .emissiveSampler  = noMipSampler,
    });
    REQUIRE(matA.IsValid());
    REQUIRE(matB.IsValid());
    f.scene.CreateEntity().set(scene::StaticMeshComponent{mesh, matA});
    f.scene.CreateEntity().set(scene::StaticMeshComponent{mesh, matB});
    f.scene.UpdateTransforms();

    BlitAndSamplerTrace trace;
    f.BeginFrame();
    REQUIRE(f.renderSystem.LoadScene(f.scene));
    if(f.device.SupportsLinearBlit(VK_FORMAT_R8G8B8A8_SRGB))
    {
        // Only sharedTex generates mips (4->2, 2->1 = 2 blits); noMipTex generates none.
        CHECK(trace.blitCount == 2);
    }
    // Created samplers: 1 default sampler + 1 trilinear clamp/mirrored + 1 nearest repeat (cached across slots).
    CHECK(trace.createdSamplers.size() == 3);
    REQUIRE(f.renderSystem.Render({}));
    f.Finish();
}

TEST_CASE("ForwardLitPass draws mixed SoA geometries with dummy vertex streams", "[renderer][vulkan]")
{
    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));
    f.BeginFrame();

    // Position-only mesh (uses dummy normal, tangent, texCoord, color with stride = 0).
    const auto posOnlyMesh = f.AddTriangle();

    // Full-attribute mesh (all 5 SoA streams present).
    scene::GeometryData fullData;
    fullData.name       = "full";
    fullData.positions  = {f.positions.begin(), f.positions.end()};
    fullData.normals    = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
    fullData.tangents   = {{1, 0, 0, 1}, {1, 0, 0, 1}, {1, 0, 0, 1}};
    fullData.texCoords  = {{0, 0}, {1, 0}, {0.5f, 1}};
    fullData.colors     = {{1, 0, 0, 1}, {0, 1, 0, 1}, {0, 0, 1, 1}};
    fullData.indices    = {0, 1, 2};
    const auto fullGeo  = f.resourceStorage.AddGeometry(std::move(fullData));
    const auto fullMesh = f.resourceStorage.AddMesh({"full", fullGeo, 0, 3});
    REQUIRE(fullMesh.IsValid());

    f.scene.CreateEntity().set(scene::StaticMeshComponent{posOnlyMesh});
    f.scene.CreateEntity().set(scene::StaticMeshComponent{fullMesh});
    f.scene.UpdateTransforms();

    REQUIRE(f.renderSystem.LoadScene(f.scene));
    DrawTrace trace;
    REQUIRE(f.renderSystem.Render({}));
    CHECK(trace.draws.size() == 2);
    f.Finish();
}

TEST_CASE("RenderSystem uploads pre-mipped BC7 compressed textures without blit mipgen", "[renderer][vulkan]")
{
    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));
    if(!f.device.SupportsSampledImageFormat(VK_FORMAT_BC7_SRGB_BLOCK))
        SKIP("Physical device does not support BC7 compressed textures.");

    const auto         mesh = f.AddTriangle();
    scene::TextureData bc7Tex;
    bc7Tex.name       = "bc7_mipped";
    bc7Tex.width      = 8U;
    bc7Tex.height     = 8U;
    bc7Tex.mipLevels  = 4U;
    bc7Tex.format     = scene::TextureFormat::BC7;
    bc7Tex.colorSpace = scene::TextureColorSpace::SRGB;
    bc7Tex.pixels.assign(scene::CalcTextureTotalByteSize(8U, 8U, 4U, scene::TextureFormat::BC7), 0U);
    const auto texId = f.resourceStorage.AddTexture(std::move(bc7Tex));
    REQUIRE(texId.IsValid());

    scene::MaterialData mat;
    mat.baseColorTexture = texId;
    const auto matId     = f.resourceStorage.AddMaterial(std::move(mat));
    REQUIRE(matId.IsValid());

    f.scene.CreateEntity().set(scene::StaticMeshComponent{mesh, matId});
    f.scene.UpdateTransforms();

    f.BeginFrame();
    REQUIRE(f.renderSystem.LoadScene(f.scene));
    REQUIRE(f.renderSystem.Render({}));
    f.Finish();
}

TEST_CASE("DDS BC1 compressed texture imports via glTF and renders expected sampled color", "[renderer][vulkan][asset]")
{
    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));
    if(!f.device.SupportsSampledImageFormat(VK_FORMAT_BC1_RGBA_SRGB_BLOCK))
        SKIP("Physical device does not support BC1 compressed textures.");

    // Build a 4x4 BC1 (DX10 sRGB) DDS with 3 mip levels (4x4, 2x2, 1x1 -> 3 * 8 = 24 bytes),
    // each block encoding solid pure red: color0 = RGB565(31,0,0) = 0xF800, color1 = 0x0000, indices = 0.
    std::vector<uint8_t> dds(4U + 124U + 20U + 24U, 0U);
    auto                 writeU32 = [&](size_t off, uint32_t v) { std::memcpy(dds.data() + off, &v, 4U); };
    dds[0]                        = 'D';
    dds[1]                        = 'D';
    dds[2]                        = 'S';
    dds[3]                        = ' ';
    writeU32(4U + 0U, 124U);
    writeU32(4U + 4U, 0x00021007U);
    writeU32(4U + 8U, 4U);
    writeU32(4U + 12U, 4U);
    writeU32(4U + 24U, 3U);
    writeU32(4U + 72U, 32U);
    writeU32(4U + 76U, 0x4U);
    std::memcpy(dds.data() + 4U + 80U, "DX10", 4U);
    writeU32(4U + 104U, 0x1000U);
    writeU32(128U + 0U, 72U);  // DXGI_FORMAT_BC1_UNORM_SRGB
    writeU32(128U + 4U, 3U);   // D3D10_RESOURCE_DIMENSION_TEXTURE2D
    writeU32(128U + 12U, 1U);  // arraySize = 1
    for(size_t mip = 0; mip < 3U; ++mip)
    {
        const size_t base = 148U + mip * 8U;
        dds[base + 0U]    = 0x00U;  // color0 low byte  (0xF800)
        dds[base + 1U]    = 0xF8U;  // color0 high byte
        dds[base + 2U]    = 0x00U;  // color1 = 0x0000
        dds[base + 3U]    = 0x00U;
    }

    // Full-screen-covering triangle with UVs and indices.
    std::vector<uint8_t> bin(72U, 0U);
    const float          pos[9] = {-1.F, -1.F, 0.F, 3.F, -1.F, 0.F, -1.F, 3.F, 0.F};
    const float          uv[6]  = {0.F, 0.F, 2.F, 0.F, 0.F, 2.F};
    const uint32_t       idx[3] = {0U, 1U, 2U};
    std::memcpy(bin.data() + 0U, pos, sizeof(pos));
    std::memcpy(bin.data() + 36U, uv, sizeof(uv));
    std::memcpy(bin.data() + 60U, idx, sizeof(idx));

    const std::string json = R"({
      "asset":{"version":"2.0"},
      "extensionsUsed":["MSFT_texture_dds"],
      "scenes":[{"nodes":[0]}],
      "nodes":[{"mesh":0}],
      "meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2,"material":0}]}],
      "materials":[{"emissiveTexture":{"index":0},"emissiveFactor":[1,1,1]}],
      "textures":[{"source":0,"extensions":{"MSFT_texture_dds":{"source":1}}}],
      "images":[{"uri":"missing.png"},{"uri":"red.dds"}],
      "buffers":[{"uri":"tri.bin","byteLength":72}],
      "bufferViews":[
        {"buffer":0,"byteOffset":0,"byteLength":36},
        {"buffer":0,"byteOffset":36,"byteLength":24},
        {"buffer":0,"byteOffset":60,"byteLength":12}
      ],
      "accessors":[
        {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[-1,-1,0],"max":[3,3,0]},
        {"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"},
        {"bufferView":2,"componentType":5125,"count":3,"type":"SCALAR"}
      ]
    })";

    {
        asset::test::Files            files;
        asset::test::ScopedFileSystem scope(&files);
        files.bytes["models/red.gltf"] = {json.begin(), json.end()};
        files.bytes["models/tri.bin"]  = std::move(bin);
        files.bytes["models/red.dds"]  = std::move(dds);

        REQUIRE(asset::ImportGLTF(f.scene, "models/red.gltf"));
    }
    f.scene.UpdateTransforms();

    f.BeginFrame();
    REQUIRE(f.renderSystem.LoadScene(f.scene));
    REQUIRE(f.renderSystem.Render({}));
    rhi::CapturedFrame frame;
    REQUIRE(f.device.EndOffscreenFrame(&frame));

    const size_t center = (frame.height / 2U) * frame.rowPitch + (frame.width / 2U) * 4U;
    const int    r      = std::to_integer<int>(frame.bytes.at(center + 0U));
    const int    g      = std::to_integer<int>(frame.bytes.at(center + 1U));
    const int    b      = std::to_integer<int>(frame.bytes.at(center + 2U));
    CHECK(r > 150);
    CHECK(g == b);
    CHECK(r > g * 4);
}

TEST_CASE("ForwardLitPass discards fragments below alphaCutoff in AlphaMode::Mask", "[renderer][vulkan]")
{
    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));

    scene::GeometryData geo;
    geo.name         = "mask_tri";
    geo.positions    = {{-1.F, -1.F, 0.F}, {3.F, -1.F, 0.F}, {-1.F, 3.F, 0.F}};
    geo.texCoords    = {{0.F, 0.F}, {2.F, 0.F}, {0.F, 2.F}};
    geo.indices      = {0U, 1U, 2U};
    const auto geoId = f.resourceStorage.AddGeometry(std::move(geo));
    const auto mesh  = f.resourceStorage.AddMesh({"mask_tri", geoId, 0U, 3U});
    REQUIRE(mesh.IsValid());

    auto captureCenterR = [&](float alpha, float cutoff, scene::AlphaMode mode) {
        scene::MaterialData mat;
        mat.baseColorFactor = {1.F, 1.F, 1.F, alpha};
        mat.emissiveFactor  = {1.F, 0.F, 0.F};
        mat.alphaMode       = mode;
        mat.alphaCutoff     = cutoff;
        const auto matId    = f.resourceStorage.AddMaterial(std::move(mat));
        REQUIRE(matId.IsValid());

        auto entity = f.scene.CreateEntity();
        entity.set(scene::StaticMeshComponent{mesh, matId});
        f.scene.UpdateTransforms();

        f.BeginFrame();
        REQUIRE(f.renderSystem.UnloadScene());
        REQUIRE(f.renderSystem.LoadScene(f.scene));
        REQUIRE(f.renderSystem.Render({}));
        rhi::CapturedFrame frame;
        REQUIRE(f.device.EndOffscreenFrame(&frame));
        REQUIRE(f.renderSystem.UnloadScene());
        REQUIRE(f.scene.DestroyEntity(entity));

        const size_t center = (frame.height / 2U) * frame.rowPitch + (frame.width / 2U) * 4U;
        return std::to_integer<int>(frame.bytes.at(center + 0U));
    };

    const int discarded = captureCenterR(0.2F, 0.5F, scene::AlphaMode::Mask);
    const int kept      = captureCenterR(0.8F, 0.5F, scene::AlphaMode::Mask);
    const int opaque    = captureCenterR(0.2F, 0.5F, scene::AlphaMode::Opaque);

    CHECK(discarded < 20);
    CHECK(kept > 150);
    CHECK(opaque > 150);
}

TEST_CASE("DecodeBc7 decodes solid mode 6 blocks and handles reserved or short inputs", "[render][bc7]")
{
    // Mode 6: bit 6 set (0x40), all remaining endpoint/p-bit/index bits set -> solid white RGBA(255,255,255,255).
    std::array<uint8_t, 16> whiteBlock{};
    whiteBlock.fill(0xFFU);
    whiteBlock[0] = 0xC0U;  // bits 0..5 = 0, bit 6 = 1 (mode 6), bit 7 = 1

    const auto rgba = render::DecodeBc7(whiteBlock, 3U, 2U);
    REQUIRE(rgba.size() == 3U * 2U * 4U);
    for(uint8_t channel : rgba)
        CHECK(channel == 255U);

    // Reserved mode (all zero low byte) yields transparent black.
    const std::array<uint8_t, 16> reservedBlock{};
    const auto                    black = render::DecodeBc7(reservedBlock, 4U, 4U);
    REQUIRE(black.size() == 4U * 4U * 4U);
    for(uint8_t channel : black)
        CHECK(channel == 0U);

    // Short input safely yields zeroed output.
    const std::array<uint8_t, 8> shortInput{};
    const auto                   shortOut = render::DecodeBc7(shortInput, 4U, 4U);
    REQUIRE(shortOut.size() == 4U * 4U * 4U);
    for(uint8_t channel : shortOut)
        CHECK(channel == 0U);
}

TEST_CASE("RenderSystem schedules post-scene passes on the same RenderGraph", "[renderer][vulkan]")
{
    struct CountingPostPass final : render::IPass
    {
        int setupCount   = 0;
        int executeCount = 0;

        void Setup(render::RenderGraphPass& pass) override
        {
            ++setupCount;
            pass.AddColorOutput("FinalColor", {}, "SceneColor");
        }

        bool Execute(render::RenderGraphContext&) override
        {
            ++executeCount;
            return true;
        }
    };

    test::RenderFixture f;
    REQUIRE(f.renderSystem.Init(f.device));

    CountingPostPass postPass;
    f.renderSystem.SetPostSceneGraphBuilder([&](render::RenderGraph& graph, std::string_view sceneColor) -> std::string_view {
        CHECK(sceneColor == "SceneColor");
        graph.AddPass("PostOverlay", postPass);
        return "FinalColor";
    });

    f.BeginFrame();
    REQUIRE(f.renderSystem.Render({}));
    rhi::CapturedFrame frame;
    REQUIRE(f.device.EndOffscreenFrame(&frame));
    CHECK(postPass.setupCount == 1);
    CHECK(postPass.executeCount == 1);

    // Clearing the builder resets the graph and falls back to presenting SceneColor directly.
    f.device.WaitIdle();
    f.renderSystem.SetPostSceneGraphBuilder(nullptr);

    f.BeginFrame();
    REQUIRE(f.renderSystem.Render({}));
    REQUIRE(f.device.EndOffscreenFrame(&frame));
    CHECK(postPass.executeCount == 1);
}
