#include "render_graph_internal.h"
#include "base/log.h"
#include "profiler/profiler.h"
#include "rhi/device.h"
#include "rhi/command_buffer.h"
#include "rhi/gpu_profiler.h"
#include <algorithm>
#include <cstdlib>
#include <optional>
#include <string>

namespace spark::render {
const rhi::ImageView& RenderGraphContext::GetTexture(const RenderGraphTexture& texture) const
{
    if(std::find(m_pass.m_sampled.begin(), m_pass.m_sampled.end(), &texture) == m_pass.m_sampled.end())
    {
        SPARK_LOG_CRITICAL("Pass '{}' accessed undeclared input '{}'.", m_pass.m_name, texture.GetName());
        std::abort();
    }
    const auto& graph = m_pass.m_graph;
    return graph.m_frames[m_device.GetFrameContextIndex()].images[graph.m_plan->Index(&texture)]->GetView();
}

bool RenderGraph::SetupAttachments(Frame& frame)
{
    frame.images.resize(m_plan->textures.size());
    frame.states.resize(m_plan->textures.size());
    for(size_t i = 0; i < frame.images.size(); ++i)
    {
        if(i == m_plan->backbuffer || frame.images[i])
            continue;
        frame.images[i] = m_device->CreateImage(m_plan->textures[i].image);
        if(!frame.images[i])
        {
            SPARK_LOG_ERROR("Could not create graph texture {}.", i);
            return false;
        }
    }
    return true;
}

bool RenderGraph::Record(Frame& frame, const rhi::ImageView& output, rhi::CommandBuffer& cmd)
{
    SPARK_PROFILE_SCOPE("RenderGraph::Record");
    using State = Frame::TextureState;
    using Op    = rhi::RenderPassDepthStencilOps;
    constexpr State sampled{VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT};
    constexpr State color{VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT};
    constexpr State depth{VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                          VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                          VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};

    // Only publish state after Device accepts the complete command buffer.
    auto& states    = frame.pendingStates;
    states          = frame.states;
    auto transition = [&](uint32_t index, State next) {
        auto& prev = states[index];
        if(prev.layout == sampled.layout && next.layout == sampled.layout)
            return true;
        const auto& image = *frame.images[index];
        cmd.ImageBarrier(image, {.srcStageMask     = prev.stages,
                                 .srcAccessMask    = prev.access,
                                 .dstStageMask     = next.stages,
                                 .dstAccessMask    = next.access,
                                 .oldLayout        = prev.layout,
                                 .newLayout        = next.layout,
                                 .subresourceRange = {image.GetView().GetAspectMask(), 0, 1, 0, 1}});
        if(cmd.HasError())
        {
            SPARK_LOG_ERROR("Barrier failed for graph texture {}.", index);
            return false;
        }
        prev = next;
        return true;
    };

    for(const auto& pass : m_plan->passes)
    {
        rhi::RenderPassInfo info{};
        const auto&         first = *pass.nodes.front();
        for(auto index : pass.sampled)
            if(!transition(index, sampled))
                return false;
        if(pass.color != UINT32_MAX)
        {
            const bool external = pass.color == m_plan->backbuffer;
            if(!external && !transition(pass.color, color))
                return false;
            info.colorAttachments[0]      = external ? &output : &frame.images[pass.color]->GetView();
            info.colorAttachmentCount     = 1;
            info.colorAttachmentLoadMask  = pass.loadColor;
            info.colorAttachmentStoreMask = pass.storeColor;
            if(first.m_clearColor)
            {
                info.colorAttachmentClearMask = 1;
                info.clearColorValue[0]       = *first.m_clearColor;
            }
        }
        if(pass.depth != UINT32_MAX)
        {
            info.depthStencilAttachment = &frame.images[pass.depth]->GetView();
            if(pass.loadDepth)
            {
                if(!transition(pass.depth, depth))
                    return false;
                info.depthStencilOps |= static_cast<uint32_t>(Op::Load);
            }
            else
            {
                // First writer in this slot. The frame fence covered its last use.
                // RHI begins discarded depth in UNDEFINED and transitions it implicitly.
                states[pass.depth] = depth;
            }
            if(first.m_clearDepth)
            {
                info.depthStencilOps |= static_cast<uint32_t>(Op::Clear);
                info.clearDepthStencilValue = *first.m_clearDepth;
            }
            if(pass.storeDepth)
                info.depthStencilOps |= static_cast<uint32_t>(Op::Store);
        }
        info.renderArea.extent = m_plan->textures[pass.color != UINT32_MAX ? pass.color : pass.depth].image.extent;
        std::string passZoneName;
        if(pass.nodes.size() == 1)
        {
            passZoneName = first.m_name;
        }
        else
        {
            passZoneName = "RenderPass: ";
            for(size_t i = 0; i < pass.nodes.size(); ++i)
            {
                if(i > 0)
                    passZoneName += " + ";
                passZoneName += pass.nodes[i]->m_name;
            }
        }
        rhi::GpuZoneScope passGpuZone(*m_device, cmd, passZoneName);
        if(!cmd.BeginRenderPass(info))
        {
            SPARK_LOG_ERROR("BeginRenderPass failed for '{}'.", first.m_name);
            return false;
        }
        struct EndScope
        {
            rhi::CommandBuffer& cmd;
            ~EndScope()
            {
                if(cmd.IsRenderPassOpen())
                    cmd.EndRenderPass();
            }
        } scope{cmd};
        for(auto* node : pass.nodes)
        {
            SPARK_PROFILE_SCOPE_DYN(node->m_name.c_str());
            std::optional<rhi::GpuZoneScope> nodeGpuZone;
            if(pass.nodes.size() > 1)
                nodeGpuZone.emplace(*m_device, cmd, node->m_name);
            RenderGraphContext context(*m_device, cmd, info, *node);
            if(!node->m_implementation->Execute(context) || cmd.HasError() || !cmd.IsRenderPassOpen() || m_invalid)
            {
                SPARK_LOG_ERROR("Pass execution failed in '{}'.", node->m_name);
                return false;
            }
        }
    }

    m_device->CollectGpuProfiler(cmd);
    return true;
}

bool RenderGraph::Execute(rhi::Device& device)
{
    SPARK_PROFILE_SCOPE("RenderGraph::Execute");
    if(!Valid() || m_executing || (m_device && m_device != &device) || device.GetFrameContextCount() == 0
       || m_lastFrame == device.GetFrameId())
        return false;
    const auto* output = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorOnly).colorAttachments[0];
    if(!output)
        return false;
    const auto extent = output->GetImage().GetExtent();
    if(extent.width != m_plan->output.extent.width || extent.height != m_plan->output.extent.height
       || output->GetImage().GetFormat() != m_plan->output.format)
    {
        SPARK_LOG_ERROR("Backbuffer changed. Recompile the graph before execution.");
        return false;
    }
    m_device    = &device;
    m_lastFrame = device.GetFrameId();
    m_frames.resize(device.GetFrameContextCount());
    auto& frame = m_frames[device.GetFrameContextIndex()];
    m_executing = true;
    struct Guard
    {
        bool& executing;
        ~Guard() { executing = false; }
    } guard{m_executing};
    if(!SetupAttachments(frame))
    {
        m_failed = true;
        return false;
    }
    auto cmd = device.AllocateCommandBuffer();
    if(!cmd || !Record(frame, *output, *cmd) || !device.Submit(cmd))
    {
        m_failed = true;
        SPARK_LOG_ERROR("Failed to record or enqueue render graph.");
        return false;
    }
    frame.states.swap(frame.pendingStates);
    return true;
}
}  // namespace spark::render
