#include "render_graph_internal.h"
#include "base/log.h"
#include <algorithm>
#include <cmath>

namespace spark::render {
namespace {
bool SameExtent(VkExtent2D a, VkExtent2D b)
{
    return a.width == b.width && a.height == b.height;
}
VkExtent2D EffectiveRenderExtent(const BackbufferInfo& out)
{
    return (out.renderExtent.width != 0U && out.renderExtent.height != 0U) ? out.renderExtent : out.extent;
}
bool ResolveSize(float value, uint32_t base, TextureSizeMode mode, uint32_t& result)
{
    if(!std::isfinite(value) || value <= 0)
        return false;
    double pixels = value;
    if(mode == TextureSizeMode::Absolute)
    {
        if(std::floor(pixels) != pixels)
            return false;
    }
    else if(mode == TextureSizeMode::BackbufferRelative || mode == TextureSizeMode::RenderRelative)
    {
        pixels = std::max(1., pixels * base);
    }
    else
        return false;
    if(pixels > UINT32_MAX)
        return false;
    result = static_cast<uint32_t>(pixels);
    return true;
}
}  // namespace
RenderGraph::RenderGraph()  = default;
RenderGraph::~RenderGraph() = default;

void RenderGraph::Reset()
{
    if(m_executing || m_settingUp)
    {
        Error("Reset", "Cannot reset during Setup or Execute");
        return;
    }
    m_plan.reset();
    m_frames.clear();
    m_device    = nullptr;
    m_lastFrame = UINT64_MAX;
    m_passes.clear();
    m_byName.clear();
    m_textures.clear();
    m_root    = nullptr;
    m_invalid = m_frozen = m_failed = false;
}

bool RenderGraph::ValidatePasses() const
{
    if(!m_root || m_root->m_depth)
    {
        SPARK_LOG_ERROR("RenderGraph needs a color backbuffer source.");
        return false;
    }
    for(auto& t : m_textures)
    {
        if(!t->m_writer)
        {
            SPARK_LOG_ERROR("Missing writer for '{}'.", t->m_name);
            return false;
        }
    }
    for(auto& p : m_passes)
    {
        const auto reject = [&](const char* reason, const RenderGraphTexture* t = nullptr) {
            SPARK_LOG_ERROR("Pass '{}', texture '{}': {}", p->m_name, t ? t->GetName() : std::string_view{"-"}, reason);
            return false;
        };
        if(!p->m_color && !p->m_depth)
            return reject("Missing output");
        if(p->m_colorInput && p->m_colorInput->m_depth)
            return reject("Color input requires a color writer", p->m_colorInput);
        if(p->m_depthInput && !p->m_depthInput->m_depth)
            return reject("Depth input requires a depth writer", p->m_depthInput);
        if(p->m_clearColor && (!p->m_color || p->m_colorInput))
            return reject("Clear requires a new color attachment", p->m_color);
        if(p->m_clearDepth && (!p->m_depth || !(p->m_clearDepth->depth >= 0.f && p->m_clearDepth->depth <= 1.f)))
            return reject("Invalid depth clear", p->m_depth);
        if(p->m_depthInput && std::find(p->m_sampled.begin(), p->m_sampled.end(), p->m_depthInput) != p->m_sampled.end())
            return reject("Cannot sample the bound depth attachment", p->m_depthInput);
    }
    return true;
}

bool RenderGraph::BuildExecutionOrder(std::vector<RenderGraphPass*>& order) const
{
    std::vector<uint8_t>          marks(m_passes.size());
    std::vector<RenderGraphPass*> stack;
    auto                          visit = [&](auto& self, RenderGraphPass* pass, bool live) -> bool {
        auto& mark = marks[pass->m_index];
        if(mark == 2)
            return true;
        if(mark == 1)
        {
            std::string path;
            for(auto* p : stack)
                path += p->m_name + " -> ";
            SPARK_LOG_ERROR("Cycle: {}{}", path, pass->m_name);
            return false;
        }
        mark = 1;
        stack.push_back(pass);
        auto inputs = pass->m_sampled;
        if(pass->m_colorInput)
            inputs.push_back(pass->m_colorInput);
        if(pass->m_depthInput)
            inputs.push_back(pass->m_depthInput);
        std::stable_sort(inputs.begin(), inputs.end(),
                         [](auto* a, auto* b) { return a->m_writer->m_index < b->m_writer->m_index; });
        for(auto* t : inputs)
            if(!self(self, t->m_writer, live))
                return false;
        stack.pop_back();
        mark = 2;
        if(live)
            order.push_back(pass);
        return true;
    };
    if(!visit(visit, m_root->m_writer, true))
        return false;
    // Dead branches must still be structurally valid.
    for(auto& pass : m_passes)
        if(!visit(visit, pass.get(), false))
            return false;
    return true;
}

bool RenderGraph::CompileTextures(Plan& plan, const std::vector<RenderGraphPass*>& order) const
{
    const auto&                       out          = plan.output;
    const VkExtent2D                  renderExtent = EffectiveRenderExtent(out);
    std::vector<rhi::ImageCreateInfo> resolved(m_textures.size());
    std::vector<unsigned>             readers(m_textures.size());
    plan.mapping.resize(m_textures.size(), UINT32_MAX);
    for(auto& t : m_textures)
    {
        const auto&      desc       = t->m_desc;
        auto&            image      = resolved[t->m_index];
        const VkExtent2D baseExtent = (desc.sizeMode == TextureSizeMode::RenderRelative) ? renderExtent : out.extent;
        image.format                = desc.format == VK_FORMAT_UNDEFINED ? out.format : desc.format;
        if(!ResolveSize(desc.width, baseExtent.width, desc.sizeMode, image.extent.width)
           || !ResolveSize(desc.height, baseExtent.height, desc.sizeMode, image.extent.height)
           || rhi::IsDepthStencilFormat(image.format) != t->m_depth || image.format == VK_FORMAT_S8_UINT)
        {
            SPARK_LOG_ERROR("Invalid extent or format for '{}'.", t->m_name);
            return false;
        }
        image.usage = t->m_depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }
    for(auto& p : m_passes)
    {
        auto* depth      = p->m_depth ? p->m_depth : p->m_depthInput;
        auto  compatible = [&](const RenderGraphTexture* a, const RenderGraphTexture* b, bool format) {
            if(!a || !b)
                return true;
            const auto& left  = resolved[a->m_index];
            const auto& right = resolved[b->m_index];
            if(SameExtent(left.extent, right.extent) && (!format || left.format == right.format))
                return true;
            SPARK_LOG_ERROR("Pass '{}': incompatible '{}' and '{}'.", p->m_name, a->m_name, b->m_name);
            return false;
        };
        if(!compatible(p->m_color, depth, false) || !compatible(p->m_color, p->m_colorInput, true))
            return false;
    }
    // An in-place continuation must be the only live consumer of the old version.
    for(auto* p : order)
    {
        for(auto* t : p->m_sampled)
            ++readers[t->m_index];
        if(p->m_colorInput)
            ++readers[p->m_colorInput->m_index];
    }
    for(auto* p : order)
    {
        for(auto* t : p->m_sampled)
        {
            auto& image = plan.textures[plan.Index(t)].image;
            if(rhi::GetImageAspectMask(image.format) & VK_IMAGE_ASPECT_STENCIL_BIT)
            {
                SPARK_LOG_ERROR("Cannot sample combined depth/stencil '{}'.", t->m_name);
                return false;
            }
            image.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        }
        for(auto* t : {p->m_color, p->m_depth})
        {
            if(!t)
                continue;
            auto& index = plan.mapping[t->m_index];
            if(t == p->m_color && p->m_colorInput)
            {
                if(readers[p->m_colorInput->m_index] != 1)
                {
                    SPARK_LOG_ERROR("Pass '{}': cannot overwrite shared version '{}'.", p->m_name, p->m_colorInput->m_name);
                    return false;
                }
                index = plan.Index(p->m_colorInput);
            }
            else
            {
                index = static_cast<uint32_t>(plan.textures.size());
                plan.textures.push_back({resolved[t->m_index]});
            }
        }
    }
    plan.backbuffer   = plan.Index(m_root);
    const auto& image = plan.textures[plan.backbuffer].image;
    if(!SameExtent(image.extent, out.extent) || image.format != out.format || image.usage != VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
    {
        SPARK_LOG_ERROR("Incompatible backbuffer source '{}'.", m_root->m_name);
        return false;
    }
    return true;
}

bool RenderGraph::CompilePasses(Plan& plan, const std::vector<RenderGraphPass*>& order) const
{
    for(auto* p : order)
    {
        // No subpass transition: the continuation can only blend into the current color.
        const bool merge = p->m_colorInput && !plan.passes.empty() && plan.passes.back().nodes.back()->m_color == p->m_colorInput
                           && !p->m_depth && !p->m_depthInput && p->m_sampled.empty();
        if(!merge)
        {
            auto& pass     = plan.passes.emplace_back();
            pass.color     = plan.Index(p->m_color);
            pass.depth     = plan.Index(p->m_depth ? p->m_depth : p->m_depthInput);
            pass.loadColor = p->m_colorInput != nullptr;
            pass.loadDepth = p->m_depthInput != nullptr;
            for(auto* t : p->m_sampled)
                pass.sampled.push_back(plan.Index(t));
            const auto current = static_cast<uint32_t>(plan.passes.size() - 1);
            for(auto index : pass.sampled)
                plan.textures[index].lastUse = current;
            for(auto index : {pass.color, pass.depth})
                if(index != UINT32_MAX)
                    plan.textures[index].lastUse = current;
        }
        auto& pass = plan.passes.back();
        pass.nodes.push_back(p);
        pass.names.push_back(p->m_name);
    }
    for(size_t i = 0; i < plan.passes.size(); ++i)
    {
        auto& pass = plan.passes[i];
        if(pass.color == plan.backbuffer && i + 1 != plan.passes.size())
        {
            SPARK_LOG_ERROR("Backbuffer spans multiple render passes at '{}'. Add a final output pass.", pass.names.front());
            return false;
        }
        pass.storeColor = pass.color != UINT32_MAX && (pass.color == plan.backbuffer || plan.textures[pass.color].lastUse > i);
        pass.storeDepth = pass.depth != UINT32_MAX && plan.textures[pass.depth].lastUse > i;
    }
    return true;
}

bool RenderGraph::Compile(const BackbufferInfo& output)
{
    if(m_settingUp || m_executing || m_failed || m_invalid)
        return false;
    if((output.renderExtent.width == 0U) != (output.renderExtent.height == 0U))
    {
        SPARK_LOG_ERROR("Invalid render graph renderExtent.");
        return false;
    }
    if(m_plan && SameExtent(output.extent, m_plan->output.extent)
       && SameExtent(EffectiveRenderExtent(output), EffectiveRenderExtent(m_plan->output))
       && output.format == m_plan->output.format)
        return true;
    m_plan.reset();
    if(!output.extent.width || !output.extent.height || output.format == VK_FORMAT_UNDEFINED
       || rhi::IsDepthStencilFormat(output.format))
    {
        SPARK_LOG_ERROR("Invalid render graph output.");
        return false;
    }
    auto plan    = std::make_unique<Plan>();
    plan->output = output;
    std::vector<RenderGraphPass*> order;
    if(!ValidatePasses() || !BuildExecutionOrder(order) || !CompileTextures(*plan, order) || !CompilePasses(*plan, order))
        return false;
    m_frames.clear();
    m_plan   = std::move(plan);
    m_frozen = true;
    return true;
}
uint32_t RenderGraph::GetCompiledPassCount() const
{
    return Valid() ? static_cast<uint32_t>(m_plan->passes.size()) : 0;
}
std::span<const std::string_view> RenderGraph::GetPassNames(uint32_t index) const
{
    if(index >= GetCompiledPassCount())
        return {};
    return m_plan->passes[index].names;
}
std::optional<CompiledTextureInfo> RenderGraph::GetCompiledTextureInfo(std::string_view name) const
{
    auto it = m_byName.find(std::string(name));
    if(!Valid() || it == m_byName.end())
        return {};
    auto index = m_plan->Index(it->second);
    if(index == UINT32_MAX)
        return {};
    const auto& image = m_plan->textures[index].image;
    return CompiledTextureInfo{index, image.extent, image.format, image.usage, index == m_plan->backbuffer};
}
}  // namespace spark::render
