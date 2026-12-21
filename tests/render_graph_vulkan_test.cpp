#include "render/render_graph/render_graph.h"
#include "rhi/device.h"
#include "rhi/graphics_pipeline.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <array>
#include <fstream>
#include <deque>
#include <functional>
#include <utility>

namespace {
using namespace spark;
using namespace spark::render;
constexpr BackbufferInfo         screen{{96, 64}, VK_FORMAT_R8G8B8A8_UNORM};
constexpr RenderGraphTextureDesc depth{.format = VK_FORMAT_D32_SFLOAT};

struct ProbePass final : IPass
{
    RenderGraphPass*                         node{};
    std::function<bool(RenderGraphContext&)> draw;
    void                                     Setup(RenderGraphPass& pass) override { node = &pass; }
    bool                                     Execute(RenderGraphContext& context) override { return draw(context); }
};

struct Fixture
{
    rhi::Context          context;
    rhi::Device           device;
    std::deque<ProbePass> passes;
    RenderGraph           graph;
    explicit Fixture(BackbufferInfo output = screen)
    {
        if(volkInitialize() != VK_SUCCESS)
            SKIP("No Vulkan loader");
        REQUIRE(context.InitInstance(nullptr, 0));
        REQUIRE(context.InitDevice(nullptr, 0, VK_NULL_HANDLE));
        REQUIRE(device.SetContext(context));
        REQUIRE(device.InitOffscreenBackbuffer(output.extent, output.format, 2));
        graph.SetBackbufferSource("out");
    }
    ~Fixture() { device.ShutdownOffscreenBackbuffer(); }
    void Begin()
    {
        REQUIRE(device.NextFrameContext());
        REQUIRE(device.BeginOffscreenFrame());
    }
    rhi::CapturedFrame Capture()
    {
        rhi::CapturedFrame frame;
        REQUIRE(graph.Execute(device));
        REQUIRE(device.EndOffscreenFrame(&frame));
        return frame;
    }
    ProbePass& Add(std::string_view name)
    {
        auto& pass = passes.emplace_back();
        graph.AddPass(name, pass);
        return pass;
    }
    ProbePass& Color(std::string_view name, std::string_view input = {})
    {
        auto& p = Add(name);
        p.node->AddColorOutput(name, {}, input);
        return p;
    }
};
int channel(const rhi::CapturedFrame& image, uint32_t x, uint32_t y, uint32_t c = 0)
{
    return std::to_integer<int>(image.bytes.at(y * image.rowPitch + x * 4 + c));
}
struct Trace
{
    static inline Trace*              active;
    unsigned                          begins = 0, ends = 0;
    std::vector<VkImageMemoryBarrier> barriers;
    std::vector<VkCommandBuffer>      commands;
    PFN_vkCmdBeginRenderPass          begin   = std::exchange(vkCmdBeginRenderPass, Begin);
    PFN_vkCmdEndRenderPass            end     = std::exchange(vkCmdEndRenderPass, End);
    PFN_vkCmdPipelineBarrier          barrier = std::exchange(vkCmdPipelineBarrier, Barrier);
    Trace() { active = this; }
    ~Trace()
    {
        vkCmdBeginRenderPass = begin;
        vkCmdEndRenderPass   = end;
        vkCmdPipelineBarrier = barrier;
        active               = nullptr;
    }
    static VKAPI_ATTR void VKAPI_CALL Begin(VkCommandBuffer cmd, const VkRenderPassBeginInfo* info, VkSubpassContents contents)
    {
        ++active->begins;
        active->commands.push_back(cmd);
        active->begin(cmd, info, contents);
    }
    static VKAPI_ATTR void VKAPI_CALL End(VkCommandBuffer cmd)
    {
        ++active->ends;
        active->end(cmd);
    }
    static VKAPI_ATTR void VKAPI_CALL Barrier(VkCommandBuffer              cmd,
                                              VkPipelineStageFlags         src,
                                              VkPipelineStageFlags         dst,
                                              VkDependencyFlags            flags,
                                              uint32_t                     n,
                                              const VkMemoryBarrier*       m,
                                              uint32_t                     nb,
                                              const VkBufferMemoryBarrier* b,
                                              uint32_t                     ni,
                                              const VkImageMemoryBarrier*  images)
    {
        for(uint32_t i = 0; i < ni; ++i)
            active->barriers.push_back(images[i]);
        active->barrier(cmd, src, dst, flags, n, m, nb, b, ni, images);
    }
};
std::vector<uint32_t> Shader(const char* file)
{
    std::ifstream stream(file, std::ios::binary | std::ios::ate);
    REQUIRE(stream);
    const auto length = static_cast<std::streamsize>(stream.tellg());
    REQUIRE(length > 0);
    REQUIRE(length % 4 == 0);
    std::vector<uint32_t> data(length / 4);
    stream.seekg(0);
    REQUIRE(stream.read(reinterpret_cast<char*>(data.data()), length));
    return data;
}

// Reuse S04's real shaders. Each live frame slot has its own descriptor set.
struct Draws
{
    rhi::Device&                          device;
    std::vector<uint32_t>                 depthPS    = Shader(SPARK_GRAPH_DEPTH_PS);
    std::vector<uint32_t>                 triangleVS = Shader(SPARK_GRAPH_SHADER_DIR "triangle_VSMain.vert.spv"),
                                          trianglePS = Shader(SPARK_GRAPH_SHADER_DIR "triangle_PSMain.frag.spv");
    std::vector<uint32_t>                 quadVS     = Shader(SPARK_GRAPH_SHADER_DIR "composite_VSMain.vert.spv"),
                                          quadPS     = Shader(SPARK_GRAPH_SHADER_DIR "composite_PSMain.frag.spv");
    const rhi::PipelineLayout*            layout{};
    const rhi::Sampler*                   sampler{};
    std::vector<rhi::DescriptorSetHandle> sets;
    explicit Draws(rhi::Device& d)
        : device(d)
    {
        const VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                                   VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        const auto*                        setLayout = d.RequestDescriptorSetLayout(std::span{&binding, 1});
        REQUIRE(setLayout);
        layout = d.RequestPipelineLayout(std::span{&setLayout, 1});
        REQUIRE(layout);
        sampler = d.RequestSampler({});
        REQUIRE(sampler);
        for(unsigned i = 0; i < d.GetFrameContextCount(); ++i)
        {
            sets.push_back(d.AllocateDescriptorSet(*setLayout));
            REQUIRE(sets.back());
        }
    }
    ~Draws() { device.WaitIdle(); }
    bool Triangle(RenderGraphContext& ctx, bool test = false, bool write = false)
    {
        auto& info = ctx.GetRenderPassInfo();
        auto pipeline = device.RequestGraphicsPipeline(info, {.vertexSpirv = triangleVS,
                                                              .fragmentSpirv = info.colorAttachmentCount ? trianglePS : depthPS,
                                                              .vertexEntry      = "VSMain",
                                                              .fragmentEntry    = "PSMain",
                                                              .depthTestEnable  = test,
                                                              .depthWriteEnable = write});
        if(!pipeline)
            return false;
        auto& cmd = ctx.GetCommandBuffer();
        cmd.BindGraphicsPipeline(*pipeline);
        cmd.SetViewportAndScissor(info.renderArea);
        cmd.Draw(3);
        return !cmd.HasError();
    }
    bool Quad(RenderGraphContext& ctx, const RenderGraphTexture& texture)
    {
        auto& info     = ctx.GetRenderPassInfo();
        auto& cmd      = ctx.GetCommandBuffer();
        auto& set      = sets[device.GetFrameContextIndex()];
        auto  pipeline = device.RequestGraphicsPipeline(
            info, {.vertexSpirv = quadVS, .fragmentSpirv = quadPS, .vertexEntry = "VSMain", .fragmentEntry = "PSMain", .pipelineLayout = layout});
        if(!pipeline || !(set->IsFrozen() || set->WriteCombinedImageSampler(0, ctx.GetTexture(texture), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)))
            return false;
        cmd.BindGraphicsPipeline(*pipeline);
        cmd.SetViewportAndScissor(info.renderArea);
        cmd.BindDescriptorSet(0, *set);
        cmd.Draw(6);
        return !cmd.HasError();
    }
};
TEST_CASE("V01 V02 V16: execute only once in a valid frame", "[graph][vulkan]")
{
    Fixture  f;
    unsigned calls = 0;
    auto&    p     = f.Color("out");
    p.node->SetClearColor(0, {.float32 = {1, 0, 0, 1}});
    p.draw = [&](auto& ctx) {
        ++calls;
        CHECK_FALSE(f.graph.Execute(ctx.GetDevice()));
        return true;
    };
    CHECK_FALSE(f.graph.Execute(f.device));
    REQUIRE(f.graph.Compile({{64, 64}, screen.format}));
    CHECK_FALSE(f.graph.Execute(f.device));
    f.Begin();
    CHECK_FALSE(f.graph.Execute(f.device));
    REQUIRE(f.graph.Compile(screen));
    auto capture = f.Capture();
    CHECK_FALSE(f.graph.Execute(f.device));
    CHECK(calls == 1);
    bool red = true;
    for(unsigned y = 0; y < capture.height; y++)
        for(unsigned x = 0; x < capture.width; x++)
            red &= channel(capture, x, y) == 255 && channel(capture, x, y, 1) == 0 && channel(capture, x, y, 2) == 0
                   && channel(capture, x, y, 3) == 255;
    CHECK(red);
}
TEST_CASE("V03 V04 V11 V12: S04 offscreen triangle and composite", "[graph][vulkan]")
{
    constexpr BackbufferInfo back{{640, 360}, VK_FORMAT_R8G8B8A8_SRGB};
    Fixture                  f(back);
    Draws                    draw(f.device);
    auto&                    scene = f.Add("scene");
    scene.node->AddColorOutput("image", {TextureSizeMode::Absolute, 256, 256, VK_FORMAT_R8G8B8A8_UNORM});
    scene.node->SetClearColor(0, {.float32 = {0.12f, 0.18f, 0.27f, 1.f}});
    scene.draw  = [&](auto& ctx) { return draw.Triangle(ctx); };
    auto& p     = f.Color("out");
    auto& image = p.node->AddTextureInput("image");
    p.node->SetClearColor(0, {.float32 = {0.025f, 0.025f, 0.035f, 1.f}});
    std::vector<uint64_t> ids(f.device.GetFrameContextCount());
    p.draw = [&](auto& ctx) {
        const auto id    = ctx.GetTexture(image).GetId();
        auto&      saved = ids[f.device.GetFrameContextIndex()];
        if(saved)
            CHECK(saved == id);
        else
        {
            CHECK(std::find(ids.begin(), ids.end(), id) == ids.end());
            saved = id;
        }
        CHECK(ctx.GetRenderPassInfo().colorAttachments[0] == &f.device.GetBackbufferImageView());
        return draw.Quad(ctx, image);
    };
    REQUIRE(f.graph.Compile(back));
    for(unsigned i = 0; i < 2 * ids.size() + 3; i++)
    {
        f.Begin();
        Trace trace;
        REQUIRE(f.graph.Execute(f.device));
        REQUIRE(trace.commands.size() == 2);
        CHECK(trace.commands.front() == trace.commands.back());
        CHECK(trace.ends == 2);
        REQUIRE(trace.barriers.size() == 2);
        CHECK(trace.barriers[0].oldLayout == (i < ids.size() ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
        CHECK(trace.barriers[0].newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        CHECK(trace.barriers[1].oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        CHECK(trace.barriers[1].newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        CHECK(trace.barriers[1].srcAccessMask & VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        if(i == 3 || i == 2 * ids.size() + 2)
        {
            rhi::CapturedFrame capture;
            REQUIRE(f.device.EndOffscreenFrame(&capture));
            CHECK(channel(capture, 320, 180) > channel(capture, 1, 1));
            CHECK(channel(capture, 120, 180, 2) > channel(capture, 120, 180));
            if(i == 3)
            {
                std::ofstream file("graph_s04.rgba", std::ios::binary);
                for(unsigned y = 0; y < capture.height; y++)
                    file.write(reinterpret_cast<const char*>(capture.bytes.data() + y * capture.rowPitch), capture.width * 4);
                REQUIRE(file);
            }
        }
        else
            REQUIRE(f.device.EndOffscreenFrame());
    }
}
TEST_CASE("V05 V06: depth-only triangle followed by depth sample or test", "[graph][vulkan]")
{
    Fixture f;
    Draws   draw(f.device);
    auto&   pre = f.Add("prepass");
    pre.node->SetDepthStencilOutput("depth", depth);
    pre.node->SetClearDepthStencil({1, 0});
    pre.draw = [&](auto& ctx) {
        CHECK(ctx.GetRenderPassInfo().colorAttachmentCount == 0);
        CHECK(ctx.GetRenderPassInfo().depthStencilOps & static_cast<uint32_t>(rhi::RenderPassDepthStencilOps::Store));
        return draw.Triangle(ctx, true, true);
    };
    auto& p = f.Color("out");
    p.node->SetClearColor(0, {.float32 = {1, 0, 0, 1}});
    bool sample = false;
    SECTION("sample")
    {
        sample  = true;
        auto& t = p.node->AddTextureInput("depth");
        p.draw  = [&](auto& ctx) { return draw.Quad(ctx, t); };
    }
    SECTION("equal depth rejected by LESS")
    {
        p.node->SetDepthStencilInput("depth");
        p.draw = [&](auto& ctx) {
            CHECK(ctx.GetRenderPassInfo().depthStencilOps == static_cast<uint32_t>(rhi::RenderPassDepthStencilOps::Load));
            return draw.Triangle(ctx, true, false);
        };
    }
    REQUIRE(f.graph.Compile(screen));
    f.Begin();
    Trace trace;
    auto  frame = f.Capture();
    REQUIRE_FALSE(trace.barriers.empty());
    CHECK(trace.barriers.front().subresourceRange.aspectMask == VK_IMAGE_ASPECT_DEPTH_BIT);
    CHECK(channel(frame, 48, 32) == (sample ? 0 : 255));
    CHECK(channel(frame, 16, 32) == 255);
}
TEST_CASE("V07 V09: UI continuation preserves scene and depth is discarded", "[graph][vulkan]")
{
    Fixture f;
    auto&   a = f.Color("scene");
    a.node->SetClearColor(0, {.float32 = {0, 0, 1, 1}});
    a.node->SetDepthStencilOutput("D", depth);
    a.node->SetClearDepthStencil({1, 0});
    a.draw = [](auto& ctx) {
        CHECK(ctx.GetRenderPassInfo().depthStencilOps == static_cast<uint32_t>(rhi::RenderPassDepthStencilOps::Clear));
        return true;
    };
    auto& ui = f.Color("out", "scene");
    ui.draw  = [](auto& ctx) {
        const VkClearAttachment red{VK_IMAGE_ASPECT_COLOR_BIT, 0, {.color = {.float32 = {1, 0, 0, 1}}}};
        const VkClearRect       left{{{0, 0}, {48, 64}}, 0, 1};
        vkCmdClearAttachments(ctx.GetCommandBuffer().GetCommandBuffer(), 1, &red, 1, &left);
        return true;
    };
    REQUIRE(f.graph.Compile(screen));
    f.Begin();
    Trace trace;
    auto  capture = f.Capture();
    CHECK(trace.begins == 1);
    CHECK(trace.ends == 1);
    CHECK(channel(capture, 10, 32) == 255);
    CHECK(channel(capture, 78, 32, 2) == 255);
}
TEST_CASE("V08 V10: split continuation preserves LOAD and repeated reads reuse layout", "[graph][vulkan]")
{
    Fixture f;
    Draws   draw(f.device);
    auto&   x = f.Color("x");
    x.node->SetClearColor(0, {});
    x.draw  = [](auto&) { return true; };
    auto& a = f.Color("a");
    a.node->SetClearColor(0, {.float32 = {1, 0, 0, 1}});
    a.draw  = [](auto& ctx) { return ctx.GetRenderPassInfo().colorAttachmentStoreMask == 1; };
    auto& b = f.Color("b", "a");
    b.node->AddTextureInput("x");
    b.draw      = [](auto& ctx) { return ctx.GetRenderPassInfo().colorAttachmentLoadMask == 1; };
    auto& final = f.Color("out");
    final.node->AddTextureInput("x");
    auto& t    = final.node->AddTextureInput("b");
    final.draw = [&](auto& ctx) { return draw.Quad(ctx, t); };
    REQUIRE(f.graph.Compile(screen));
    f.Begin();
    Trace trace;
    auto  capture = f.Capture();
    CHECK(channel(capture, 48, 32) == 255);
    CHECK(trace.begins == 4);
    CHECK(std::count_if(trace.barriers.begin(), trace.barriers.end(),
                        [](auto& b) { return b.newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; })
          == 2);
    CHECK(std::any_of(trace.barriers.begin(), trace.barriers.end(), [](auto& b) {
        return b.oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL && b.newLayout == b.oldLayout
               && (b.dstAccessMask & VK_ACCESS_COLOR_ATTACHMENT_READ_BIT);
    }));
}
TEST_CASE("V13: rebuild relative attachments and rebind output after resize", "[graph][vulkan]")
{
    Fixture  f;
    uint64_t previous = 0;
    auto&    p        = f.Color("out");
    p.node->SetDepthStencilOutput("depth", depth);
    p.node->SetClearColor(0, {.float32 = {0, 1, 0, 1}});
    p.draw = [&](auto& ctx) {
        auto& info = ctx.GetRenderPassInfo();
        CHECK(info.depthStencilAttachment->GetId() != previous);
        previous = info.depthStencilAttachment->GetId();
        CHECK(info.depthStencilAttachment->GetImage().GetExtent().width == info.renderArea.extent.width);
        return true;
    };
    for(auto width : {640u, 1280u})
    {
        f.device.ShutdownOffscreenBackbuffer();
        BackbufferInfo out{{width, width * 9 / 16}, screen.format};
        REQUIRE(f.device.InitOffscreenBackbuffer(out.extent, out.format, 2));
        REQUIRE(f.graph.Compile(out));
        f.Begin();
        auto capture = f.Capture();
        REQUIRE(capture.width == width);
        CHECK(channel(capture, width - 1, capture.height - 1, 1) == 255);
    }
}

TEST_CASE("V14: failed pass closes scope and stops subsequent work", "[graph][vulkan]")
{
    Fixture  f;
    unsigned failAt = 1;
    SECTION("first pass") {}
    SECTION("second pass")
    {
        failAt = 2;
    }
    unsigned calls    = 0;
    auto     callback = [&](auto&) { return ++calls != failAt; };
    f.Color("a").draw = callback;
    auto& b           = f.Color("b");
    b.node->AddTextureInput("a");
    b.draw     = callback;
    auto& last = f.Color("out");
    last.node->AddTextureInput("b");
    last.draw = callback;
    REQUIRE(f.graph.Compile(screen));
    f.Begin();
    Trace trace;
    CHECK_FALSE(f.graph.Execute(f.device));
    CHECK(calls == failAt);
    CHECK(trace.begins == failAt);
    CHECK(trace.ends == failAt);
    CHECK_FALSE(f.graph.Execute(f.device));
    REQUIRE(f.device.EndOffscreenFrame());
    f.device.WaitIdle();
    f.graph.Reset();
    f.Color("out").draw = [](auto&) { return true; };
    f.graph.SetBackbufferSource("out");
    REQUIRE(f.graph.Compile(screen));
    f.Begin();
    REQUIRE(f.graph.Execute(f.device));
    REQUIRE(f.device.EndOffscreenFrame());
}

// Inject only before the operation reaches Vulkan. Restore the Volk entry before teardown.
template <class Fn>
struct Reject
{
    Fn& entry;
    Fn  original;
    Reject(Fn& target, Fn replacement)
        : entry(target)
        , original(std::exchange(entry, replacement))
    {
    }
    ~Reject() { entry = original; }
};
VKAPI_ATTR VkResult VKAPI_CALL FailView(VkDevice, const VkImageViewCreateInfo*, const VkAllocationCallbacks*, VkImageView*)
{
    return VK_ERROR_OUT_OF_HOST_MEMORY;
}
VKAPI_ATTR VkResult VKAPI_CALL FailAllocation(VkDevice, const VkCommandBufferAllocateInfo*, VkCommandBuffer*)
{
    return VK_ERROR_OUT_OF_HOST_MEMORY;
}
VKAPI_ATTR VkResult VKAPI_CALL FailBegin(VkCommandBuffer, const VkCommandBufferBeginInfo*)
{
    return VK_ERROR_OUT_OF_HOST_MEMORY;
}
VKAPI_ATTR VkResult VKAPI_CALL FailFramebuffer(VkDevice, const VkFramebufferCreateInfo*, const VkAllocationCallbacks*, VkFramebuffer*)
{
    return VK_ERROR_OUT_OF_HOST_MEMORY;
}
VKAPI_ATTR VkResult VKAPI_CALL FailEnd(VkCommandBuffer)
{
    return VK_ERROR_OUT_OF_HOST_MEMORY;
}
VKAPI_ATTR VkResult VKAPI_CALL FailFlush(VkQueue, uint32_t, const VkSubmitInfo*, VkFence)
{
    return VK_ERROR_OUT_OF_HOST_MEMORY;
}

TEST_CASE("V15 V18: failure before recording, enqueue or flush", "[graph][vulkan]")
{
    Fixture  f;
    unsigned calls = 0;
    auto&    p     = f.Color("out");
    p.node->SetDepthStencilOutput("D", depth);
    p.draw = [&](auto&) {
        ++calls;
        return true;
    };
    REQUIRE(f.graph.Compile(screen));
    f.Begin();
    Trace trace;
    SECTION("image view creation")
    {
        Reject reject(vkCreateImageView, FailView);
        CHECK_FALSE(f.graph.Execute(f.device));
        CHECK(calls == 0);
    }
    SECTION("command allocation")
    {
        Reject reject(vkAllocateCommandBuffers, FailAllocation);
        CHECK_FALSE(f.graph.Execute(f.device));
        CHECK(calls == 0);
    }
    SECTION("command recording start")
    {
        Reject reject(vkBeginCommandBuffer, FailBegin);
        CHECK_FALSE(f.graph.Execute(f.device));
        CHECK(calls == 0);
    }
    SECTION("framebuffer creation")
    {
        Reject reject(vkCreateFramebuffer, FailFramebuffer);
        CHECK_FALSE(f.graph.Execute(f.device));
        CHECK(calls == 0);
    }
    SECTION("enqueue")
    {
        Reject reject(vkEndCommandBuffer, FailEnd);
        CHECK_FALSE(f.graph.Execute(f.device));
        CHECK(calls == 1);
    }
    SECTION("late flush")
    {
        REQUIRE(f.graph.Execute(f.device));
        Reject reject(vkQueueSubmit, FailFlush);
        CHECK_FALSE(f.device.EndOffscreenFrame());
        CHECK(calls == 1);
    }
    CHECK(trace.begins == calls);
    CHECK(trace.ends == calls);
    CHECK_FALSE(f.graph.Execute(f.device));
}

TEST_CASE("V17: reuse graph with a different device only after reset", "[graph][vulkan]")
{
    // Both devices borrow the same Context. Keep a single Volk dispatch table.
    Fixture     f;
    rhi::Device other;
    REQUIRE(other.SetContext(f.context));
    REQUIRE(other.InitOffscreenBackbuffer(screen.extent, screen.format, 2));
    struct DrawPass final : IPass
    {
        void Setup(RenderGraphPass& node) override
        {
            node.AddColorOutput("out", {});
            node.SetDepthStencilOutput("depth", depth);
        }
        bool Execute(RenderGraphContext&) override { return true; }
    } draw;
    RenderGraph g;
    auto        build = [&]() {
        g.AddPass("draw", draw);
        g.SetBackbufferSource("out");
        REQUIRE(g.Compile(screen));
    };
    build();
    f.Begin();
    REQUIRE(g.Execute(f.device));
    REQUIRE(f.device.EndOffscreenFrame());
    f.device.WaitIdle();
    REQUIRE(other.NextFrameContext());
    REQUIRE(other.BeginOffscreenFrame());
    CHECK_FALSE(g.Execute(other));
    g.Reset();
    build();
    REQUIRE(g.Execute(other));
    REQUIRE(other.EndOffscreenFrame());
    other.ShutdownOffscreenBackbuffer();
    g.Reset();
}

TEST_CASE("V11: slot-local sampled views contain the current frame's color", "[graph][vulkan]")
{
    Fixture  f;
    Draws    draw(f.device);
    unsigned frame = 0;
    auto&    scene = f.Color("scene");
    scene.draw     = [&](auto& ctx) {
        const VkClearAttachment color{VK_IMAGE_ASPECT_COLOR_BIT, 0, {.color = {.float32 = {float(frame) / 255.f, 0, 0, 1}}}};
        const VkClearRect rect{ctx.GetRenderPassInfo().renderArea, 0, 1};
        vkCmdClearAttachments(ctx.GetCommandBuffer().GetCommandBuffer(), 1, &color, 1, &rect);
        return true;
    };
    auto& final   = f.Color("out");
    auto& texture = final.node->AddTextureInput("scene");
    final.draw    = [&](auto& ctx) { return draw.Quad(ctx, texture); };
    REQUIRE(f.graph.Compile(screen));
    for(frame = 1; frame <= 2 * f.device.GetFrameContextCount() + 3; frame++)
    {
        f.Begin();
        CHECK(channel(f.Capture(), 48, 32) == static_cast<int>(frame));
    }
}
}  // namespace

TEST_CASE("IPass registration, culling and merged execution across frames", "[graph][vulkan]")
{
    struct Step final : IPass
    {
        std::string& trace;
        const char*  name;
        const char*  input;
        int          setups = 0;
        Step(std::string& trace, const char* name, const char* input = "")
            : trace(trace)
            , name(name)
            , input(input)
        {
        }
        void Setup(RenderGraphPass& node) override
        {
            ++setups;
            node.AddColorOutput(name, {}, input);
            if(!*input)
                node.SetClearColor(0, {});
        }
        bool Execute(RenderGraphContext&) override
        {
            trace += name;
            return true;
        }
    };
    std::string trace;
    Step        scene(trace, "scene"), ui(trace, "out", "scene"), unused(trace, "unused");
    Fixture     f;
    f.graph.AddPass("ui", ui);
    f.graph.AddPass("dead", unused);
    f.graph.AddPass("scene", scene);
    for(int i = 0; i < 2; ++i)
    {
        REQUIRE(f.graph.Compile(screen));
        REQUIRE(f.graph.GetCompiledPassCount() == 1);
        f.Begin();
        f.Capture();
    }
    CHECK(trace == "sceneoutsceneout");
    CHECK(scene.setups == 1);
    CHECK(ui.setups == 1);
    CHECK(unused.setups == 1);
    f.device.WaitIdle();
    f.graph.Reset();
    f.graph.AddPass("scene", scene);
    CHECK(scene.setups == 2);
}
