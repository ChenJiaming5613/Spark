#include <array>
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
    float position[2];
    float uv[2];
};

constexpr uint32_t kTextureWidth   = 64;
constexpr uint32_t kTextureHeight  = 64;
constexpr uint32_t kTextureSet     = 0;
constexpr uint32_t kTextureBinding = 0;

using Pixel = std::array<std::uint8_t, 4>;
static_assert(sizeof(Pixel) == 4);

struct UploadData
{
    std::array<Vertex, 4>        vertices;
    std::array<std::uint16_t, 6> indices;
    alignas(4) std::array<Pixel, kTextureWidth * kTextureHeight> pixels;
};

constexpr VkDeviceSize kVertexOffset  = offsetof(UploadData, vertices);
constexpr VkDeviceSize kIndexOffset   = offsetof(UploadData, indices);
constexpr VkDeviceSize kTextureOffset = offsetof(UploadData, pixels);
constexpr uint32_t     kIndexCount    = 6;

constexpr std::array<VkVertexInputBindingDescription, 1> kVertexBindings{{
    {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX},
}};

constexpr std::array<VkVertexInputAttributeDescription, 2> kVertexAttributes{{
    {0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, position)},
    {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
}};

constexpr std::array<VkDescriptorSetLayoutBinding, 1> kTextureBindings{{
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

UploadData MakeUploadData()
{
    UploadData data{
        .vertices = {{
            {{-0.75F, -0.75F}, {0.0F, 0.0F}},
            {{0.75F, -0.75F}, {1.0F, 0.0F}},
            {{0.75F, 0.75F}, {1.0F, 1.0F}},
            {{-0.75F, 0.75F}, {0.0F, 1.0F}},
        }},
        .indices  = {0, 1, 2, 2, 3, 0},
        .pixels   = {},
    };

    constexpr Pixel light{240, 240, 240, 255};
    constexpr Pixel dark{48, 58, 78, 255};
    constexpr Pixel marker{240, 65, 55, 255};

    for(uint32_t y = 0; y < kTextureHeight; ++y)
    {
        for(uint32_t x = 0; x < kTextureWidth; ++x)
        {
            const bool lightTile = ((x / 8) + (y / 8)) % 2 == 0;
            auto&      pixel     = data.pixels[y * kTextureWidth + x];
            pixel                = lightTile ? light : dark;

            if(x < 12 && y < 12)
                pixel = marker;
        }
    }

    return data;
}

class TexturedQuadSampleApp final : public spark::application::Application
{
public:
    ~TexturedQuadSampleApp() override
    {
        if(m_stagingBuffer || m_geometryBuffer || m_texture)
            GetWSI().GetDevice().WaitIdle();
    }

    std::string GetName() override { return "Spark Sample: Textured Quad"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool RenderFrame(double, double) override
    {
        auto& device = GetWSI().GetDevice();
        if(!InitResources(device))
            return false;

        auto renderPassInfo = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorOnly);
        renderPassInfo.clearColorValue[0] = VkClearColorValue{.float32 = {0.04F, 0.04F, 0.04F, 1.0F}};

        const rhi::GraphicsPipelineDesc pipelineDesc{
            .vertexSpirv      = m_vertexSpirv,
            .fragmentSpirv    = m_fragmentSpirv,
            .vertexEntry      = "VSMain",
            .fragmentEntry    = "PSMain",
            .topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .cullMode         = VK_CULL_MODE_NONE,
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

        const bool recorded = cmd->BindGraphicsPipeline(*pipeline) && cmd->SetViewportAndScissor(renderPassInfo.renderArea)
                              && cmd->BindDescriptorSet(kTextureSet, *m_textureSet)
                              && cmd->BindVertexBuffer(0, *m_geometryBuffer, kVertexOffset)
                              && cmd->BindIndexBuffer(*m_geometryBuffer, kIndexOffset, VK_INDEX_TYPE_UINT16)
                              && cmd->DrawIndexed(kIndexCount);

        cmd->EndRenderPass();
        return recorded && device.Submit(cmd);
    }

private:
    bool InitResources(rhi::Device& device)
    {
        if(m_textureSet)
            return true;

        if(!spark::utils::ReadFile("shaders/textured_quad_VSMain.vert.spv", m_vertexSpirv)
           || !spark::utils::ReadFile("shaders/textured_quad_PSMain.frag.spv", m_fragmentSpirv))
            return false;

        const UploadData data = MakeUploadData();
        m_stagingBuffer       = device.CreateBuffer({
            .size       = sizeof(data),
            .usage      = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            .memoryType = rhi::BufferMemoryType::HostVisible,
        });
        if(!m_stagingBuffer || !m_stagingBuffer->WriteHostData(0, std::as_bytes(std::span{&data, 1})))
            return false;

        m_geometryBuffer = device.CreateBuffer({
            .size = kTextureOffset,
            .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            .memoryType = rhi::BufferMemoryType::DeviceLocal,
        });
        m_texture        = device.CreateImage({
            .format = VK_FORMAT_R8G8B8A8_UNORM,
            .extent = {kTextureWidth, kTextureHeight},
            .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        });
        if(!m_geometryBuffer || !m_texture)
            return false;

        auto             uploadCmd = device.AllocateCommandBuffer();
        rhi::FenceHandle uploadDone;
        if(!uploadCmd || !RecordUpload(*uploadCmd) || !device.Submit(uploadCmd, &uploadDone) || !uploadDone
           || !uploadDone->WaitFence())
            return false;

        m_stagingBuffer.Reset();
        return InitTextureSet(device);
    }

    bool RecordUpload(rhi::CommandBuffer& cmd) const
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
            .imageExtent = {kTextureWidth, kTextureHeight, 1},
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
        m_sampler                    = device.RequestSampler({
            .minFilter    = VK_FILTER_NEAREST,
            .magFilter    = VK_FILTER_NEAREST,
            .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        });
        const auto* textureSetLayout = device.RequestDescriptorSetLayout(kTextureBindings);
        if(!m_sampler || !textureSetLayout)
            return false;

        const std::array<const rhi::DescriptorSetLayout*, 1> setLayouts{textureSetLayout};
        m_pipelineLayout = device.RequestPipelineLayout(setLayouts);
        if(!m_pipelineLayout)
            return false;

        auto textureSet = device.AllocateDescriptorSet(*textureSetLayout);
        if(!textureSet || !textureSet->WriteCombinedImageSampler(kTextureBinding, m_texture->GetView(), *m_sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL))
            return false;

        m_textureSet = std::move(textureSet);
        return true;
    }

    rhi::BufferHandle          m_stagingBuffer;
    rhi::BufferHandle          m_geometryBuffer;
    rhi::ImageHandle           m_texture;
    const rhi::Sampler*        m_sampler = nullptr;
    rhi::DescriptorSetHandle   m_textureSet;
    const rhi::PipelineLayout* m_pipelineLayout = nullptr;
    std::vector<uint32_t>      m_vertexSpirv;
    std::vector<uint32_t>      m_fragmentSpirv;
};

int SparkMain(int argc, char** argv)
{
    TexturedQuadSampleApp app;
    return app.Run(argc, argv) ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
