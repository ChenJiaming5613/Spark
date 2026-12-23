#include "editor/imgui_pass.h"

#include <algorithm>

#include <imgui.h>
#include <imgui_impl_vulkan.h>

#include "base/log.h"
#include "render/render_graph/render_graph_pass.h"
#include "rhi/command_buffer.h"
#include "rhi/context.h"
#include "rhi/device.h"
#include "rhi/render_pass.h"
#include "utils/file.h"

namespace spark::editor {
namespace {

bool IsSrgbFormat(VkFormat format)
{
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB || format == VK_FORMAT_A8B8G8R8_SRGB_PACK32;
}

bool ReadShader(const char* path, std::vector<uint32_t>& spirv)
{
    if(!utils::ReadFile(path, spirv))
    {
        SPARK_LOG_ERROR("Missing or invalid SPIR-V: '{}'.", path);
        spirv.clear();
        return false;
    }
    return true;
}

void CheckVkResult(VkResult result)
{
    if(result != VK_SUCCESS)
        SPARK_LOG_ERROR("ImGui Vulkan backend reported VkResult {}.", static_cast<int>(result));
}

}  // namespace

ImGuiPass::~ImGuiPass()
{
    Shutdown();
}

bool ImGuiPass::Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& pass, ImGuiPassMode mode)
{
    if(m_initialized)
        return false;

    const auto&    queueInfo  = context.GetQueueInfo();
    const auto     queueIndex = static_cast<size_t>(rhi::QueueType::Graphics);
    const uint32_t slotCount  = std::max(1U, device.GetFrameContextCount());

    ImGui_ImplVulkan_InitInfo initInfo{};
    initInfo.ApiVersion                  = VK_API_VERSION_1_1;
    initInfo.Instance                    = context.GetInstance();
    initInfo.PhysicalDevice              = context.GetPhysicalDevice();
    initInfo.Device                      = device.GetDevice();
    initInfo.QueueFamily                 = queueInfo.queueFamilyIndices[queueIndex];
    initInfo.Queue                       = queueInfo.queues[queueIndex];
    initInfo.DescriptorPoolSize          = std::max(16U, 8U + slotCount);  // font atlas + scene slots + user textures
    initInfo.MinImageCount               = 2;
    initInfo.ImageCount                  = std::max(2U, device.GetFrameContextCount());
    initInfo.PipelineInfoMain.RenderPass = device.GetRenderPass(pass);
    initInfo.PipelineInfoMain.Subpass    = 0;
    initInfo.UseDynamicRendering         = false;
    initInfo.MinAllocationSize           = 1024U * 1024U;
    initInfo.CheckVkResultFn             = CheckVkResult;

    m_srgbVertSpirv.clear();
    m_srgbFragSpirv.clear();
    if(pass.colorAttachmentCount > 0 && pass.colorAttachments[0] != nullptr
       && IsSrgbFormat(pass.colorAttachments[0]->GetImage().GetFormat()))
    {
        if(!ReadShader("shaders/imgui_srgb.vert.spv", m_srgbVertSpirv) || !ReadShader("shaders/imgui_srgb.frag.spv", m_srgbFragSpirv))
        {
            m_srgbVertSpirv.clear();
            m_srgbFragSpirv.clear();
            return false;
        }
        initInfo.CustomShaderVertCreateInfo.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        initInfo.CustomShaderVertCreateInfo.codeSize = m_srgbVertSpirv.size() * sizeof(uint32_t);
        initInfo.CustomShaderVertCreateInfo.pCode    = m_srgbVertSpirv.data();
        initInfo.CustomShaderFragCreateInfo.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        initInfo.CustomShaderFragCreateInfo.codeSize = m_srgbFragSpirv.size() * sizeof(uint32_t);
        initInfo.CustomShaderFragCreateInfo.pCode    = m_srgbFragSpirv.data();
    }

    if(initInfo.PipelineInfoMain.RenderPass == VK_NULL_HANDLE || !ImGui_ImplVulkan_Init(&initInfo))
    {
        m_srgbVertSpirv.clear();
        m_srgbFragSpirv.clear();
        SPARK_LOG_ERROR("Failed to initialize ImGui Vulkan backend.");
        return false;
    }

    m_mode           = mode;
    m_sceneInput     = nullptr;
    m_renderPassHash = rhi::RenderPass::CalculateHash(pass);
    m_initialized    = true;

    if(m_mode == ImGuiPassMode::Composite)
    {
        m_placeholderImage = device.CreateImage(rhi::ImageCreateInfo{
            .format = VK_FORMAT_R8G8B8A8_UNORM,
            .extent = {1U, 1U},
            .usage  = VK_IMAGE_USAGE_SAMPLED_BIT,
        });
        if(!m_placeholderImage)
        {
            SPARK_LOG_ERROR("Failed to create ImGui placeholder texture.");
            Shutdown();
            return false;
        }

        const VkImageView placeholderView = m_placeholderImage->GetView().GetView();
        m_sceneSlots.reserve(slotCount);
        for(uint32_t i = 0; i < slotCount; ++i)
        {
            const VkDescriptorSet set = ImGui_ImplVulkan_AddTexture(placeholderView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            if(set == VK_NULL_HANDLE)
            {
                SPARK_LOG_ERROR("Failed to allocate ImGui scene texture descriptor set.");
                Shutdown();
                return false;
            }
            m_sceneSlots.push_back({set, placeholderView});
        }
    }

    return true;
}

void ImGuiPass::NewFrame()
{
    if(m_initialized)
        ImGui_ImplVulkan_NewFrame();
}

void ImGuiPass::Setup(render::RenderGraphPass& pass)
{
    if(m_mode == ImGuiPassMode::Composite)
    {
        m_sceneInput = &pass.AddTextureInput("SceneColor");
        pass.AddColorOutput("FinalColor", {.sizeMode = render::TextureSizeMode::BackbufferRelative});
        pass.SetClearColor(0, {.float32 = {0.06F, 0.06F, 0.06F, 1.F}});
    }
    else
    {
        m_sceneInput = nullptr;
        pass.AddColorOutput("FinalColor", {.sizeMode = render::TextureSizeMode::BackbufferRelative}, "SceneColor");
    }
}

bool ImGuiPass::Execute(render::RenderGraphContext& context)
{
    if(!m_initialized || rhi::RenderPass::CalculateHash(context.GetRenderPassInfo()) != m_renderPassHash)
    {
        SPARK_LOG_ERROR("Render pass is incompatible with the ImGui pipeline.");
        return false;
    }

    if(m_mode == ImGuiPassMode::Composite)
    {
        if(!m_sceneInput)
        {
            SPARK_LOG_ERROR("ImGuiPass in Composite mode is missing SceneColor input.");
            return false;
        }
        auto&          device = context.GetDevice();
        const uint32_t slot   = device.GetFrameContextIndex();
        if(slot >= m_sceneSlots.size())
        {
            SPARK_LOG_ERROR("ImGuiPass frame slot {} out of range ({}).", slot, m_sceneSlots.size());
            return false;
        }
        const VkImageView currentView = context.GetTexture(*m_sceneInput).GetView();
        auto&             sceneSlot   = m_sceneSlots[slot];
        if(sceneSlot.boundView != currentView)
        {
            const VkDescriptorImageInfo imageInfo{
                .sampler     = VK_NULL_HANDLE,
                .imageView   = currentView,
                .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            };
            const VkWriteDescriptorSet write{
                .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet          = sceneSlot.set,
                .dstBinding      = 0,
                .descriptorCount = 1,
                .descriptorType  = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                .pImageInfo      = &imageInfo,
            };
            vkUpdateDescriptorSets(device.GetDevice(), 1, &write, 0, nullptr);
            sceneSlot.boundView = currentView;
        }
    }

    auto* data = ImGui::GetDrawData();
    if(data && data->CmdListsCount > 0)
        ImGui_ImplVulkan_RenderDrawData(data, context.GetCommandBuffer().GetCommandBuffer());
    return true;
}

uint64_t ImGuiPass::GetSceneTextureId(uint32_t frameSlot) const
{
    if(!m_initialized || m_mode != ImGuiPassMode::Composite || frameSlot >= m_sceneSlots.size())
        return 0;
    return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(m_sceneSlots[frameSlot].set));
}

void ImGuiPass::Shutdown()
{
    if(m_initialized)
    {
        for(const auto& slot : m_sceneSlots)
        {
            if(slot.set != VK_NULL_HANDLE)
                ImGui_ImplVulkan_RemoveTexture(slot.set);
        }
        m_sceneSlots.clear();
        ImGui_ImplVulkan_Shutdown();
        m_initialized = false;
    }
    m_sceneInput = nullptr;
    m_placeholderImage.Reset();
    m_srgbVertSpirv.clear();
    m_srgbFragSpirv.clear();
}

}  // namespace spark::editor
