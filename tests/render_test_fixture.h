#pragma once

#include <array>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "render/render_system.h"
#include "rhi/command_buffer.h"
#include "rhi/context.h"
#include "rhi/device.h"
#include "scene/scene.h"
#include "scene/scene_components.h"
#include "utils/file.h"

namespace spark::test {

struct ShaderFiles : utils::IFileSystem
{
    ShaderFiles() { utils::SetFileSystem(this); }
    ~ShaderFiles() override { utils::SetFileSystem(previous); }

    bool ReadFile(const char* path, std::vector<uint8_t>& bytes) override
    {
        if(missing)
            return false;
        std::ifstream file(std::string(SPARK_TEST_RENDER_SHADER_DIR) + path, std::ios::binary | std::ios::ate);
        if(!file)
            return false;
        bytes.resize(static_cast<size_t>(file.tellg()));
        file.seekg(0);
        return bool(file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())));
    }

    utils::IFileSystem* previous = utils::GetFileSystem();
    bool                missing  = false;
};

struct RenderFixture
{
    explicit RenderFixture(VkFormat format = VK_FORMAT_R8G8B8A8_UNORM)
    {
        REQUIRE(context.InitInstance(nullptr, 0));
        REQUIRE(context.InitDevice(nullptr, 0, VK_NULL_HANDLE));
        REQUIRE(device.SetContext(context));
        REQUIRE(device.InitOffscreenBackbuffer({96, 64}, format, 2));
    }

    ~RenderFixture() { device.ShutdownOffscreenBackbuffer(); }

    void BeginFrame()
    {
        REQUIRE(device.NextFrameContext());
        REQUIRE(device.BeginOffscreenFrame());
        pass = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
    }

    rhi::CommandBufferHandle BeginDraw()
    {
        auto cmd = device.AllocateCommandBuffer();
        REQUIRE(cmd);
        REQUIRE(cmd->BeginRenderPass(pass));
        return cmd;
    }

    void Finish(rhi::CommandBufferHandle& cmd)
    {
        REQUIRE(device.Submit(cmd));
        REQUIRE(device.EndOffscreenFrame());
    }

    render::GeometryGpuHandle MakeTriangle()
    {
        auto mesh = renderSystem.CreateGeometry({vertices, triangle});
        REQUIRE(mesh);
        return geometries.emplace_back(std::move(mesh));
    }

    scene::MeshID AddTriangle()
    {
        auto geometry =
            resourceStorage.AddGeometry({"triangle", {vertices.begin(), vertices.end()}, {triangle.begin(), triangle.end()}});
        auto id = resourceStorage.AddMesh({"triangle", geometry, 0, 3});
        REQUIRE(id.IsValid());
        return id;
    }

    const std::array<render::Vertex, 3>      vertices{{
        {.position = {-0.5f, -0.5f, 0.5f}},
        {.position = {0.5f, -0.5f, 0.5f}},
        {.position = {0.f, 0.5f, 0.5f}},
    }};
    static constexpr std::array<uint32_t, 3> triangle{0, 1, 2};
    ShaderFiles                              files;
    rhi::Context                             context;
    rhi::Device                              device;
    scene::Scene                             scene;
    scene::ResourceStorage&                  resourceStorage = scene.GetResourceStorage();
    render::RenderSystem                     renderSystem;
    std::vector<render::GeometryGpuHandle>   geometries;
    rhi::RenderPassInfo                      pass;
};

}  // namespace spark::test
