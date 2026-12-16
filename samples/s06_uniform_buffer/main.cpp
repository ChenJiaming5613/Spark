#include <algorithm>
#include <array>
#include <cmath>
#include <climits>
#include <memory>

#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#include "base/log.h"
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "application/application.h"
#include "rhi/buffer.h"
#include "rhi/command_buffer.h"
#include "rhi/descriptor_set.h"
#include "rhi/graphics_pipeline.h"
#include "rhi/image.h"
#include "rhi/sampler.h"
#include "rhi/wsi.h"
#include "utils/file.h"

namespace {

namespace rhi = spark::rhi;

struct Vertex
{
    float position[3];
    float uv[2];
};

constexpr uint32_t kTextureSet     = 0;
constexpr uint32_t kTextureBinding = 1;

static_assert(sizeof(glm::mat4) == 64);

struct CubeMesh
{
    std::array<Vertex, 24>        vertices;
    std::array<std::uint16_t, 36> indices;
};

constexpr VkDeviceSize kVertexOffset  = offsetof(CubeMesh, vertices);
constexpr VkDeviceSize kIndexOffset   = offsetof(CubeMesh, indices);
constexpr VkDeviceSize kTextureOffset = sizeof(CubeMesh);
static_assert(kTextureOffset % 4 == 0);
constexpr uint32_t kIndexCount = 36;

constexpr std::array<VkVertexInputBindingDescription, 1> kVertexBindings{{
    {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX},
}};

constexpr std::array<VkVertexInputAttributeDescription, 2> kVertexAttributes{{
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
    {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
}};

constexpr std::array<VkDescriptorSetLayoutBinding, 2> kBindings{{
    {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
    {
        .binding         = kTextureBinding,
        .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT,
    },
}};

constexpr VkImageSubresourceRange kColorRange{
    .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
    .baseMipLevel   = 0,
    .levelCount     = 1,
    .baseArrayLayer = 0,
    .layerCount     = 1,
};

bool IsSrgbFormat(VkFormat format)
{
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB;
}

float LinearToSrgb(float value)
{
    value = std::clamp(value, 0.F, 1.F);
    return value <= 0.0031308F ? value * 12.92F : 1.055F * std::pow(value, 1.F / 2.4F) - 0.055F;
}

CubeMesh MakeCube()
{
    constexpr float corners[8][3] = {
        {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}, {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
    };
    constexpr unsigned faces[6][4] = {
        {0, 1, 2, 3}, {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 0, 3, 7}, {4, 5, 1, 0}, {5, 4, 7, 6},
    };
    constexpr float    uv[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    constexpr unsigned order[]  = {0, 1, 2, 2, 3, 0};
    CubeMesh           data{};
    for(unsigned face = 0; face < 6; ++face)
    {
        for(unsigned j = 0; j < 4; ++j)
        {
            const auto& p               = corners[faces[face][j]];
            const auto& texcoord        = uv[j];
            data.vertices[4 * face + j] = {{p[0], p[1], p[2]}, {texcoord[0], texcoord[1]}};
        }
        for(unsigned j = 0; j < 6; ++j)
            data.indices[6 * face + j] = static_cast<uint16_t>(4 * face + order[j]);
    }

    return data;
}

class TexturedCubesApp final : public spark::application::Application
{
public:
    ~TexturedCubesApp() override
    {
        if(m_stagingBuffer || m_geometryBuffer || m_texture)
            GetWSI().GetDevice().WaitIdle();
    }

    std::string GetName() override { return "Spark Sample: Uniform Buffer - Textured Cubes"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool RenderFrame(double, double elapsedSeconds) override
    {
        auto& device = GetWSI().GetDevice();
        if(!InitResources(device))
            return false;

        auto renderPassInfo = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        if(renderPassInfo.colorAttachmentCount == 0 || !renderPassInfo.colorAttachments[0])
            return false;

        const bool  encodeSrgb            = !IsSrgbFormat(renderPassInfo.colorAttachments[0]->GetImage().GetFormat());
        const float clearValue            = encodeSrgb ? LinearToSrgb(0.04F) : 0.04F;
        renderPassInfo.clearColorValue[0] = VkClearColorValue{.float32 = {clearValue, clearValue, clearValue, 1.0F}};

        renderPassInfo.clearDepthStencilValue = {1.f, 0};
        const auto extent                     = renderPassInfo.renderArea.extent;
        if(!extent.width || !extent.height)
            return false;
        const float t = static_cast<float>(elapsedSeconds);
        auto projection = glm::perspectiveRH_ZO(glm::radians(50.f), float(extent.width) / float(extent.height), 0.1f, 100.f);
        projection[1][1] *= -1.f;
        const glm::vec3 eye{2.f * std::sin(t * 0.5f), 2.4f, 10.f};
        const glm::mat4 viewProjection = projection * glm::lookAtRH(eye, glm::vec3(0.f), glm::vec3(0, 1, 0));
        // NextFrameContext advances the frame id and frame slot together and waits before reuse.
        auto& frame = m_frames[device.GetFrameId() % m_frames.size()];
        if(!frame.camera->WriteHostData(0, std::as_bytes(std::span{&viewProjection, 1})))
            return false;

        const auto&                     fragmentSpirv = encodeSrgb ? m_fragmentSrgbSpirv : m_fragmentSpirv;
        const rhi::GraphicsPipelineDesc pipelineDesc{
            .vertexSpirv      = m_vertexSpirv,
            .fragmentSpirv    = fragmentSpirv,
            .vertexEntry      = "VSMain",
            .fragmentEntry    = "PSMain",
            .topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .cullMode         = VK_CULL_MODE_NONE,
            .depthTestEnable  = true,
            .depthWriteEnable = true,
            .vertexBindings   = kVertexBindings,
            .vertexAttributes = kVertexAttributes,
            .pipelineLayout   = m_pipelineLayout,
        };

        auto pipeline = device.RequestGraphicsPipeline(renderPassInfo, pipelineDesc);
        if(!pipeline)
            return false;

        auto cmd = device.AllocateCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(renderPassInfo))
            return false;

        bool recorded = cmd->BindGraphicsPipeline(*pipeline) && cmd->SetViewportAndScissor(renderPassInfo.renderArea)
                        && cmd->BindDescriptorSet(kTextureSet, *frame.set)
                        && cmd->BindVertexBuffer(0, *m_geometryBuffer, kVertexOffset)
                        && cmd->BindIndexBuffer(*m_geometryBuffer, kIndexOffset, VK_INDEX_TYPE_UINT16);
        for(int i = 0; recorded && i < 3; ++i)
        {
            const glm::vec3 center{2.35f * float(i - 1), 0.f, i == 1 ? 0.8f : 0.f};
            auto            model = glm::translate(glm::mat4(1.f), center);
            model                 = glm::rotate(model, i == 1 ? t : 0.35f, glm::vec3(0, 1, 0));
            recorded = cmd->PushConstants(VK_SHADER_STAGE_VERTEX_BIT, 0, std::as_bytes(std::span{&model, 1}))
                       && cmd->DrawIndexed(kIndexCount);
        }

        cmd->EndRenderPass();
        return recorded && device.Submit(cmd);
    }

private:
    bool InitResources(rhi::Device& device)
    {
        if(!m_frames.empty())
            return true;

        if(!spark::utils::ReadFile("shaders/textured_cube_VSMain.vert.spv", m_vertexSpirv)
           || !spark::utils::ReadFile("shaders/textured_cube_PSMain.frag.spv", m_fragmentSpirv)
           || !spark::utils::ReadFile("shaders/textured_cube_PSMain.srgb.frag.spv", m_fragmentSrgbSpirv))
            return false;

        std::vector<uint8_t> encoded;
        if(!spark::utils::ReadFile("texture.jpg", encoded))
            return false;
        if(encoded.empty() || encoded.size() > INT_MAX)
        {
            SPARK_LOG_ERROR("Invalid file size for texture.jpg: {}", encoded.size());
            return false;
        }

        int                                                  width = 0, height = 0;
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load_from_memory(encoded.data(), static_cast<int>(encoded.size()), &width, &height, nullptr, STBI_rgb_alpha),
            &stbi_image_free);
        if(!pixels)
        {
            SPARK_LOG_ERROR("Failed to decode texture.jpg: {}", stbi_failure_reason());
            return false;
        }
        const VkExtent2D extent{static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
        const size_t     pixelBytes = static_cast<size_t>(width) * height * 4;
        const CubeMesh   data       = MakeCube();
        m_stagingBuffer             = device.CreateBuffer({
            .size       = kTextureOffset + pixelBytes,
            .usage      = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            .memoryType = rhi::BufferMemoryType::HostVisible,
        });
        if(!m_stagingBuffer || !m_stagingBuffer->WriteHostData(0, std::as_bytes(std::span{&data, 1}))
           || !m_stagingBuffer->WriteHostData(kTextureOffset, std::as_bytes(std::span{pixels.get(), pixelBytes})))
            return false;

        m_geometryBuffer = device.CreateBuffer({
            .size = kTextureOffset,
            .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            .memoryType = rhi::BufferMemoryType::DeviceLocal,
        });
        m_texture        = device.CreateImage({
            .format = VK_FORMAT_R8G8B8A8_SRGB,
            .extent = extent,
            .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        });
        if(!m_geometryBuffer || !m_texture)
            return false;

        auto             uploadCmd = device.AllocateCommandBuffer();
        rhi::FenceHandle uploadDone;
        if(!uploadCmd || !RecordUpload(*uploadCmd, extent) || !device.Submit(uploadCmd, &uploadDone) || !uploadDone
           || !uploadDone->WaitFence())
            return false;

        m_stagingBuffer.Reset();
        return InitTextureSet(device);
    }

    bool RecordUpload(rhi::CommandBuffer& cmd, VkExtent2D extent) const
    {
        const VkBufferImageCopy copy{
            .bufferOffset = kTextureOffset,
            .imageSubresource =
                {
                    .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                    .mipLevel       = 0,
                    .baseArrayLayer = 0,
                    .layerCount     = 1,
                },
            .imageExtent = {extent.width, extent.height, 1},
        };

        return cmd.CopyBuffer(*m_stagingBuffer, *m_geometryBuffer, 0, 0, kTextureOffset)
               && cmd.BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                    VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT, *m_geometryBuffer, 0, VK_WHOLE_SIZE)
               && cmd.ImageBarrier(*m_texture,
                                   {
                                       .srcStageMask     = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                       .srcAccessMask    = 0,
                                       .dstStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                                       .dstAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                                       .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
                                       .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                       .subresourceRange = kColorRange,
                                   })
               && cmd.CopyBufferToImage(*m_stagingBuffer, *m_texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, copy)
               && cmd.ImageBarrier(*m_texture, {
                                                   .srcStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                                                   .srcAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                                                   .dstStageMask     = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                                   .dstAccessMask    = VK_ACCESS_SHADER_READ_BIT,
                                                   .oldLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                                   .newLayout        = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                                   .subresourceRange = kColorRange,
                                               });
    }

    bool InitTextureSet(rhi::Device& device)
    {
        m_sampler                    = device.CreateSampler({
            .minFilter    = VK_FILTER_NEAREST,
            .magFilter    = VK_FILTER_NEAREST,
            .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        });
        const auto* textureSetLayout = device.RequestDescriptorSetLayout(kBindings);
        if(!m_sampler || !textureSetLayout)
            return false;

        const std::array<const rhi::DescriptorSetLayout*, 1> setLayouts{textureSetLayout};
        constexpr VkPushConstantRange ranges[] = {{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4)}};
        m_pipelineLayout                       = device.RequestPipelineLayout(setLayouts, ranges);
        if(!m_pipelineLayout)
            return false;

        std::vector<FrameResources> frames(device.GetFrameContextCount());
        for(auto& frame : frames)
        {
            frame.camera =
                device.CreateBuffer({sizeof(glm::mat4), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, rhi::BufferMemoryType::HostVisible});
            frame.set = device.AllocateDescriptorSet(*textureSetLayout);
            if(!frame.camera || !frame.set || !frame.set->WriteUniformBuffer(0, *frame.camera, 0, sizeof(glm::mat4))
               || !frame.set->WriteCombinedImageSampler(kTextureBinding, m_texture->GetView(), *m_sampler,
                                                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL))
                return false;
        }
        if(frames.empty())
            return false;
        m_frames = std::move(frames);
        return true;
    }

    rhi::BufferHandle  m_stagingBuffer;
    rhi::BufferHandle  m_geometryBuffer;
    rhi::ImageHandle   m_texture;
    rhi::SamplerHandle m_sampler;
    struct FrameResources
    {
        rhi::BufferHandle        camera;
        rhi::DescriptorSetHandle set;
    };
    std::vector<FrameResources> m_frames;
    const rhi::PipelineLayout*  m_pipelineLayout = nullptr;
    std::vector<uint32_t>       m_vertexSpirv;
    std::vector<uint32_t>       m_fragmentSpirv;
    std::vector<uint32_t>       m_fragmentSrgbSpirv;
};

int SparkMain(int, char**)
{
    TexturedCubesApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
