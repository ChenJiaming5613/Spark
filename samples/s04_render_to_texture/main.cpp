#include <array>
#include <string>
#include <vector>
#include "application/application.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "rhi/graphics_pipeline.h"
#include "rhi/wsi.h"
#include "utils/file.h"

namespace {
namespace rhi = spark::rhi;
constexpr VkExtent2D kExtent{256, 256};

class RenderToTexture final : public spark::application::Application
{
public:
    ~RenderToTexture() override
    {
        if(m_sampler)
            GetWSI().GetDevice().WaitIdle();
    }
    std::string GetName() override { return "Spark Sample: Render to Texture"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

private:
    bool Init(rhi::Device& device)
    {
        if(!spark::utils::ReadFile("shaders/triangle_VSMain.vert.spv", m_sceneVS)
           || !spark::utils::ReadFile("shaders/triangle_PSMain.frag.spv", m_scenePS)
           || !spark::utils::ReadFile("shaders/composite_VSMain.vert.spv", m_quadVS)
           || !spark::utils::ReadFile("shaders/composite_PSMain.frag.spv", m_quadPS))
            return false;

        constexpr std::array<VkDescriptorSetLayoutBinding, 1> bindings{
            {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}}};
        const auto* setLayout = device.RequestDescriptorSetLayout(bindings);
        m_sampler             = device.RequestSampler({});
        if(!setLayout || !m_sampler)
            return false;

        const std::array<const rhi::DescriptorSetLayout*, 1> layouts{setLayout};
        m_quadLayout = device.RequestPipelineLayout(layouts);
        if(!m_quadLayout)
            return false;

        m_image = device.CreateImage({
            .format = VK_FORMAT_R8G8B8A8_UNORM,
            .extent = kExtent,
            .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        });
        if(!m_image)
            return false;
        m_set = device.AllocateDescriptorSet(*setLayout);
        return m_set && m_set->WriteCombinedImageSampler(0, m_image->GetView(), *m_sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    bool RenderFrame(double, double) override
    {
        auto& device = GetWSI().GetDevice();
        if(!m_set && !Init(device))
            return false;

        rhi::RenderPassInfo scene{};
        scene.colorAttachmentCount     = 1;
        scene.colorAttachments[0]      = &m_image->GetView();
        scene.colorAttachmentClearMask = 1;
        scene.colorAttachmentStoreMask = 1;
        scene.renderArea.extent        = kExtent;
        scene.clearColorValue[0]       = VkClearColorValue{.float32 = {0.12f, 0.18f, 0.27f, 1.f}};

        auto screen               = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorOnly);
        screen.clearColorValue[0] = VkClearColorValue{.float32 = {0.025f, 0.025f, 0.035f, 1.f}};

        auto scenePSO = device.RequestGraphicsPipeline(scene, {
                                                                  .vertexSpirv   = m_sceneVS,
                                                                  .fragmentSpirv = m_scenePS,
                                                                  .vertexEntry   = "VSMain",
                                                                  .fragmentEntry = "PSMain",
                                                              });
        auto quadPSO  = device.RequestGraphicsPipeline(screen, {
                                                                   .vertexSpirv    = m_quadVS,
                                                                   .fragmentSpirv  = m_quadPS,
                                                                   .vertexEntry    = "VSMain",
                                                                   .fragmentEntry  = "PSMain",
                                                                   .pipelineLayout = m_quadLayout,
                                                               });
        if(!scenePSO || !quadPSO)
            return false;

        auto a = device.AllocateCommandBuffer();
        if(!a)
            return false;

        // The offscreen pass starts and ends in COLOR_ATTACHMENT_OPTIMAL.
        // On reuse, wait for the preceding frame's fragment sampling before overwriting.
        const VkAccessFlags previousAccess = m_sampled ? VK_ACCESS_SHADER_READ_BIT : 0;
        if(!a->ImageBarrier(*m_image,
                            {
                                .srcStageMask = static_cast<VkPipelineStageFlags>(
                                    m_sampled ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT),
                                .srcAccessMask = previousAccess,
                                .dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                .oldLayout = m_sampled ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                                .newLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
                            })
           || !a->BeginRenderPass(scene))
            return false;
        const bool drewScene = a->BindGraphicsPipeline(*scenePSO) && a->SetViewportAndScissor(scene.renderArea) && a->Draw(3);
        a->EndRenderPass();
        if(!drewScene
           || !a->ImageBarrier(*m_image,
                               {
                                   .srcStageMask     = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                   .srcAccessMask    = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                   .dstStageMask     = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                   .dstAccessMask    = VK_ACCESS_SHADER_READ_BIT,
                                   .oldLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                   .newLayout        = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                   .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
                               })
           || !device.Submit(a))
            return false;

        auto b = device.AllocateCommandBuffer();
        if(!b || !b->BeginRenderPass(screen))
            return false;
        const bool drewQuad = b->BindGraphicsPipeline(*quadPSO) && b->SetViewportAndScissor(screen.renderArea)
                              && b->BindDescriptorSet(0, *m_set) && b->Draw(6);
        b->EndRenderPass();
        if(!drewQuad || !device.Submit(b))
            return false;
        m_sampled = true;
        return true;
    }

    const rhi::Sampler*        m_sampler = nullptr;
    rhi::ImageHandle           m_image;
    rhi::DescriptorSetHandle   m_set;
    bool                       m_sampled    = false;
    const rhi::PipelineLayout* m_quadLayout = nullptr;
    std::vector<uint32_t>      m_sceneVS, m_scenePS, m_quadVS, m_quadPS;
};

int SparkMain(int argc, char** argv)
{
    RenderToTexture app;
    return app.Run(argc, argv) ? 0 : 1;
}
}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
