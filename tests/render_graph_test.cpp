#include "render/render_graph/render_graph.h"
#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <type_traits>
using namespace spark::render;

namespace {
constexpr BackbufferInfo         output{{1280, 720}, VK_FORMAT_R8G8B8A8_UNORM};
constexpr RenderGraphTextureDesc depth{.format = VK_FORMAT_D32_SFLOAT};
static_assert(std::is_abstract_v<IPass> && std::has_virtual_destructor_v<IPass>);
struct CompilePass final : IPass
{
    void Setup(RenderGraphPass&) override {}
    bool Execute(RenderGraphContext&) override
    {
        FAIL("Compile invoked Execute");
        return false;
    }
};
struct Graph : RenderGraph
{
    CompilePass probe;
    Graph() { SetBackbufferSource("out"); }
    ~Graph() { Reset(); }
    RenderGraphPass& Node(std::string_view name) { return AddPass(name, probe); }
    RenderGraphPass& Color(std::string_view name, RenderGraphTextureDesc desc = {}, std::string_view input = {})
    {
        auto& p = Node(name);
        p.AddColorOutput(name, desc, input);
        return p;
    }
    CompiledTextureInfo Get(std::string_view name)
    {
        auto t = GetCompiledTextureInfo(name);
        REQUIRE(t);
        return *t;
    }
};
}  // namespace

TEST_CASE("Graph: dependency traversal, ownership and diagnostics", "[graph]")
{
    Graph g;
    auto& screen = g.Color("out");
    SECTION("U01 single output")
    {
        screen.SetClearColor(0, {});
        REQUIRE(g.Compile(output));
        CHECK(g.GetCompiledPassCount() == 1);
        CHECK(g.Get("out").backbuffer);
        CHECK(g.Get("out").extent.width == 1280);
        CHECK(g.Get("out").format == output.format);
    }
    SECTION("U02 forward reference")
    {
        auto* input    = &screen.AddTextureInput("X");
        auto& producer = g.Node("Scene");
        CHECK(&producer.AddColorOutput("X", {}) == input);
        REQUIRE(g.Compile(output));
        REQUIRE(g.GetCompiledPassCount() == 2);
        CHECK(g.GetPassNames(0).front() == "Scene");
        CHECK(g.GetPassNames(1).front() == "out");
    }
    SECTION("U03 diamond with reverse read order")
    {
        screen.AddTextureInput("B");
        screen.AddTextureInput("A");
        g.Color("A").AddTextureInput("P");
        g.Color("B").AddTextureInput("P");
        g.Color("P");
        for(int i = 0; i < 2; ++i)
        {
            REQUIRE(g.Compile(output));
            REQUIRE(g.GetCompiledPassCount() == 4);
            int j = 0;
            for(auto name : {"P", "A", "B", "out"})
                CHECK(g.GetPassNames(j++).front() == name);
        }
    }
    SECTION("U04 dead consumer does not add usage")
    {
        g.Color("debug").AddTextureInput("out");
        REQUIRE(g.Compile(output));
        CHECK_FALSE(g.GetCompiledTextureInfo("debug"));
        CHECK(g.Get("out").usage == VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        CHECK(g.GetCompiledPassCount() == 1);
    }
    SECTION("U10 stable pointers, repeated reads")
    {
        auto* x = &screen.AddTextureInput("X");
        g.Color("X");
        for(int i = 0; i < 1024; i++)
            g.Color(std::to_string(i));
        CHECK(&screen.AddTextureInput("X") == x);
        CHECK(x->GetName() == "X");
        REQUIRE(g.Compile(output));
        CHECK(g.GetCompiledPassCount() == 2);
    }
    SECTION("U28 temporary names and invalid queries")
    {
        g.Color(std::string("tmp"));
        screen.AddTextureInput(std::string("tmp"));
        REQUIRE(g.Compile(output));
        CHECK(g.GetPassNames(0).front() == "tmp");
        CHECK(g.GetPassNames(2).empty());
        CHECK_FALSE(g.GetCompiledTextureInfo("not found"));
    }
}

TEST_CASE("Graph: malformed declarations must not publish a plan", "[graph]")
{
    Graph g;
    SECTION("U05 empty")
    {
        g.Reset();
    }
    SECTION("U05 unset")
    {
        g.Reset();
        g.Color("out");
    }
    SECTION("U05 missing")
    {
        g.Color("other");
    }
    SECTION("U05 depth root")
    {
        g.Node("P").SetDepthStencilOutput("out", depth);
    }
    SECTION("U06 empty name")
    {
        g.Color("out");
        g.Color("");
    }
    SECTION("U06 duplicate pass")
    {
        g.Color("out");
        g.Node("out").AddColorOutput("x", {});
    }
    SECTION("U06 duplicate writer")
    {
        g.Color("out");
        g.Node("B").AddColorOutput("out", {});
    }
    SECTION("U07 missing texture")
    {
        g.Color("out").AddTextureInput("X");
    }
    SECTION("U07 missing depth")
    {
        g.Color("out").SetDepthStencilInput("X");
    }
    SECTION("U07 missing previous color")
    {
        g.Color("out", {}, "X");
    }
    SECTION("U07 invalid dead branch")
    {
        g.Color("out");
        g.Color("Y").AddTextureInput("X");
    }
    SECTION("U08 self read")
    {
        g.Color("out").AddTextureInput("out");
    }
    SECTION("U08 cycle")
    {
        g.Color("out").AddTextureInput("X");
        g.Color("X").AddTextureInput("out");
    }
    SECTION("U08 unreachable cycle")
    {
        g.Color("out");
        g.Color("X").AddTextureInput("Y");
        g.Color("Y").AddTextureInput("X");
    }
    SECTION("U09 no outputs")
    {
        g.Color("out");
        g.Node("Empty");
    }
    SECTION("U14 depth as color")
    {
        g.Color("out", depth);
    }
    SECTION("U14 missing depth format")
    {
        g.Color("out").SetDepthStencilOutput("D", {});
    }
    SECTION("U14 color as depth")
    {
        g.Color("out").SetDepthStencilOutput("D", {.format = output.format});
    }
    SECTION("U15 mismatched depth")
    {
        auto d  = depth;
        d.width = .5f;
        g.Color("out").SetDepthStencilOutput("D", d);
    }
    SECTION("U15 wrong extent")
    {
        g.Color("out", {.width = .5f});
    }
    SECTION("U15 wrong format")
    {
        g.Color("out", {.format = VK_FORMAT_R16G16B16A16_SFLOAT});
    }
    SECTION("U19 overwritten input still sampled")
    {
        g.Color("a");
        g.Color("b", {}, "a");
        auto& p = g.Color("out");
        p.AddTextureInput("a");
        p.AddTextureInput("b");
    }
    SECTION("U19 fork")
    {
        g.Color("a");
        g.Color("b", {}, "a");
        g.Color("c", {}, "a");
        auto& p = g.Color("out");
        p.AddTextureInput("c");
        p.AddTextureInput("b");
    }
    SECTION("U20 size mismatch")
    {
        g.Color("a", {.width = .25f});
        g.Color("out", {}, "a");
    }
    SECTION("U20 format mismatch")
    {
        g.Color("a", {.format = VK_FORMAT_R16G16B16A16_SFLOAT});
        g.Color("out", {}, "a");
    }
    SECTION("U20 same name")
    {
        g.Color("out", {}, "out");
    }
    SECTION("U23 split output")
    {
        g.Color("a");
        g.Color("b");
        g.Color("out", {}, "a").AddTextureInput("b");
    }
    SECTION("U24 invalid index")
    {
        g.Color("out").SetClearColor(1, {});
    }
    SECTION("U24 cleared continuation")
    {
        g.Color("a");
        g.Color("out", {}, "a").SetClearColor(0, {});
    }
    SECTION("U24 duplicate outputs")
    {
        g.Color("out").AddColorOutput("x", {});
    }
    SECTION("U24 clear loaded depth")
    {
        g.Node("p").SetDepthStencilOutput("D", depth);
        auto& p = g.Color("out");
        p.SetDepthStencilInput("D");
        p.SetClearDepthStencil({});
    }
    SECTION("U24 simultaneous depth read and write")
    {
        g.Node("p").SetDepthStencilOutput("D", depth);
        auto& p = g.Color("out");
        p.SetDepthStencilInput("D");
        p.SetDepthStencilOutput("B", depth);
    }
    CHECK_FALSE(g.Compile(output));
    CHECK(g.GetCompiledPassCount() == 0);
    CHECK_FALSE(g.GetCompiledTextureInfo("out"));
}

TEST_CASE("Graph: extents, formats and plan lifetime", "[graph]")
{
    Graph g;
    auto& root = g.Color("out");
    SECTION("U11 round down and clamp")
    {
        g.Color("a", {.width = .5f, .height = .5f});
        g.Color("b", {.width = .00001f});
        root.AddTextureInput("a");
        root.AddTextureInput("b");
        REQUIRE(g.Compile({{1279, 719}, output.format}));
        CHECK(g.Get("a").extent.width == 639);
        CHECK(g.Get("a").extent.height == 359);
        CHECK(g.Get("b").extent.width == 1);
    }
    SECTION("U12 resize and U16 sampled depth")
    {
        g.Node("shadow").SetDepthStencilOutput("d", {TextureSizeMode::Absolute, 2048, 2048, VK_FORMAT_D32_SFLOAT});
        root.AddTextureInput("d");
        for(auto width : {640u, 1280u})
        {
            REQUIRE(g.Compile({{width, 720}, output.format}));
            CHECK(g.Get("d").extent.width == 2048);
            CHECK(g.Get("d").usage == (VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT));
            CHECK(g.Get("out").extent.width == width);
        }
    }
    SECTION("RenderRelative resolves against renderExtent with backbuffer fallback")
    {
        g.Color("scene", {.sizeMode = TextureSizeMode::RenderRelative});
        g.Color("half", {.sizeMode = TextureSizeMode::RenderRelative, .width = .5f, .height = .5f});
        root.AddTextureInput("scene");
        root.AddTextureInput("half");

        // Fallback to backbuffer extent when renderExtent is {0, 0}.
        REQUIRE(g.Compile({{1920, 1080}, output.format}));
        CHECK(g.Get("scene").extent.width == 1920);
        CHECK(g.Get("scene").extent.height == 1080);
        CHECK(g.Get("half").extent.width == 960);
        CHECK(g.Get("half").extent.height == 540);
        CHECK(g.Get("out").extent.width == 1920);

        // Explicit renderExtent decouples scene textures from backbuffer extent.
        REQUIRE(g.Compile({{1920, 1080}, output.format, {1280, 720}}));
        CHECK(g.Get("scene").extent.width == 1280);
        CHECK(g.Get("scene").extent.height == 720);
        CHECK(g.Get("half").extent.width == 640);
        CHECK(g.Get("half").extent.height == 360);
        CHECK(g.Get("out").extent.width == 1920);
        CHECK(g.Get("out").extent.height == 1080);

        // Half-zero renderExtent is rejected.
        CHECK_FALSE(g.Compile({{1920, 1080}, output.format, {1280, 0}}));
        CHECK_FALSE(g.Compile({{1920, 1080}, output.format, {0, 720}}));
    }
    SECTION("U13 invalid sizes and U14 invalid output")
    {
        for(float size : {0.f, -1.f, 1.5f, std::numeric_limits<float>::quiet_NaN(),
                          std::numeric_limits<float>::infinity(), std::numeric_limits<float>::max()})
        {
            Graph invalid;
            invalid.Color("X", {TextureSizeMode::Absolute, size, 1});
            invalid.Color("out").AddTextureInput("X");
            CHECK_FALSE(invalid.Compile(output));
        }
        CHECK_FALSE(g.Compile({{0, 720}, output.format}));
        CHECK_FALSE(g.Compile({output.extent, VK_FORMAT_UNDEFINED}));
    }
    SECTION("U26 failed recompile")
    {
        REQUIRE(g.Compile(output));
        REQUIRE(g.Compile(output));
        CHECK_FALSE(g.Compile({}));
        CHECK(g.GetCompiledPassCount() == 0);
        REQUIRE(g.Compile(output));
        CHECK(g.GetCompiledPassCount() == 1);
    }
    SECTION("U27 frozen until reset")
    {
        REQUIRE(g.Compile(output));
        root.AddTextureInput("X");
        CHECK_FALSE(g.Compile(output));
        g.Reset();
        g.Reset();
        g.Color("out");
        g.SetBackbufferSource("out");
        CHECK(g.Compile(output));
    }
}

TEST_CASE("Graph: versioning and grouping", "[graph]")
{
    Graph g;
    SECTION("U17 offscreen sample")
    {
        g.Color("A");
        g.Color("out").AddTextureInput("A");
        REQUIRE(g.Compile(output));
        CHECK(g.GetCompiledPassCount() == 2);
        CHECK(g.Get("A").usage == (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT));
    }
    SECTION("U18 UI shares color with forward")
    {
        g.Color("A").SetDepthStencilOutput("D", depth);
        g.Color("out", {}, "A");
        REQUIRE(g.Compile(output));
        REQUIRE(g.GetCompiledPassCount() == 1);
        REQUIRE(g.GetPassNames(0).size() == 2);
        CHECK(g.GetPassNames(0)[0] == "A");
        CHECK(g.GetPassNames(0)[1] == "out");
        CHECK(g.Get("A").index == g.Get("out").index);
    }
    SECTION("U21 no lifetime aliasing")
    {
        g.Color("A");
        g.Color("B").AddTextureInput("A");
        g.Color("C").AddTextureInput("B");
        g.Color("out").AddTextureInput("C");
        REQUIRE(g.Compile(output));
        CHECK(g.Get("A").index != g.Get("C").index);
    }
    SECTION("U22 sampled input prevents merge")
    {
        g.Color("X");
        g.Color("A");
        g.Color("B", {}, "A").AddTextureInput("X");
        g.Color("out").AddTextureInput("B");
        REQUIRE(g.Compile(output));
        CHECK(g.GetCompiledPassCount() == 4);
        CHECK(g.Get("A").index == g.Get("B").index);
    }
    SECTION("U25 read depth without sampling")
    {
        g.Node("pre").SetDepthStencilOutput("d", depth);
        g.Color("out").SetDepthStencilInput("d");
        REQUIRE(g.Compile(output));
        CHECK(g.Get("d").usage == VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        CHECK(g.GetPassNames(0).front() == "pre");
    }
}

TEST_CASE("U09: Setup cannot invalidate the node being registered", "[graph]")
{
    struct ReentrantPass final : IPass
    {
        RenderGraph* graph{};
        bool         reset{};
        void         Setup(RenderGraphPass& node) override
        {
            if(reset)
                graph->Reset();
            else
                graph->AddPass("nested", *this);
            node.AddColorOutput("out", {});
        }
        bool Execute(RenderGraphContext&) override { return true; }
    } pass;
    RenderGraph graph;
    pass.graph = &graph;
    SECTION("Reset")
    {
        pass.reset = true;
    }
    SECTION("AddPass")
    {
        pass.reset = false;
    }
    graph.SetBackbufferSource("out");
    graph.AddPass("outer", pass);
    CHECK_FALSE(graph.Compile(output));
}
