#include "renderer.h"

#include <array>
#include <cstddef>
#include <utility>

#include "base/log.h"
#include "render_components.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "rhi/graphics_pipeline.h"
#include "scene/scene.h"
#include "scene/scene_components.h"
#include "utils/file.h"

namespace spark::render {
namespace {

static_assert(sizeof(glm::mat4) == 64);
constexpr VkDescriptorSetLayoutBinding kCameraBinding{
    0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr,
};
constexpr VkPushConstantRange               kModelRange{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4)};
constexpr VkVertexInputBindingDescription   kVertexBinding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
constexpr VkVertexInputAttributeDescription kVertexAttributes[]{
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
    {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, color)},
};

bool ReadShader(const char* path, std::vector<uint32_t>& spirv)
{
    if(!utils::ReadFile(path, spirv) || spirv.size() <= 5 || spirv.front() != 0x07230203U)
    {
        SPARK_LOG_ERROR("Missing or invalid SPIR-V: '{}'.", path);
        return false;
    }
    for(size_t offset = 5; offset < spirv.size();)
    {
        const auto words = spirv[offset] >> 16;
        if(words == 0 || words > spirv.size() - offset)
        {
            SPARK_LOG_ERROR("Invalid SPIR-V instruction length in '{}'.", path);
            return false;
        }
        offset += words;
    }
    return true;
}

bool DrawMesh(rhi::CommandBuffer& cmd, const Mesh& mesh, const glm::mat4& model)
{
    if(!cmd.BindVertexBuffer(0, mesh.GetVertexBuffer(), 0) || !cmd.BindIndexBuffer(mesh.GetIndexBuffer(), 0, mesh.GetIndexType())
       || !cmd.PushConstants(VK_SHADER_STAGE_VERTEX_BIT, 0, std::as_bytes(std::span{&model, 1})))
        return false;

    for(const auto& segment : mesh.GetSubMeshes())
        if(!cmd.DrawIndexed(segment.indexCount, 1, segment.firstIndex, segment.vertexOffset, 0))
            return false;
    return true;
}

}  // namespace

Renderer::~Renderer() = default;

bool Renderer::Init(rhi::Device& device)
{
    if(m_device == &device)
        return true;
    if(m_device || device.GetFrameContextCount() == 0)
    {
        SPARK_LOG_ERROR("Renderer initialization requires a valid Device and cannot change Device.");
        return false;
    }

    std::vector<uint32_t> vertexSpirv, fragmentSpirv;
    if(!ReadShader("shaders/default_VSMain.vert.spv", vertexSpirv) || !ReadShader("shaders/default_PSMain.frag.spv", fragmentSpirv))
        return false;

    const auto* layout = device.RequestDescriptorSetLayout(std::span{&kCameraBinding, 1});
    if(!layout)
        return false;
    const std::array setLayouts{layout};
    const auto*      pipelineLayout = device.RequestPipelineLayout(setLayouts, std::span{&kModelRange, 1});
    if(!pipelineLayout)
        return false;

    std::vector<FrameResources> frames(device.GetFrameContextCount());
    for(auto& frame : frames)
    {
        frame.camera =
            device.CreateBuffer({sizeof(glm::mat4), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, rhi::BufferMemoryType::HostVisible});
        frame.set = device.AllocateDescriptorSet(*layout);
        if(!frame.camera || !frame.set || !frame.set->WriteUniformBuffer(0, *frame.camera, 0, sizeof(glm::mat4)))
            return false;
    }

    m_vertexSpirv    = std::move(vertexSpirv);
    m_fragmentSpirv  = std::move(fragmentSpirv);
    m_frames         = std::move(frames);
    m_pipelineLayout = pipelineLayout;
    m_device         = &device;
    return true;
}

bool Renderer::Render(rhi::CommandBuffer& cmd, const rhi::RenderPassInfo& pass, scene::Scene& scene, const RenderView& view)
{
    if(!m_device || cmd.GetDevice() != m_device || m_failedMesh)
    {
        SPARK_LOG_ERROR("Renderer is unavailable for the command buffer's Device.");
        return false;
    }
    const auto frameId = m_device->GetFrameId();
    if(m_hasRendered && m_lastFrameId == frameId)
    {
        SPARK_LOG_ERROR("Renderer accepts only one Render call per frame.");
        return false;
    }
    m_hasRendered = true;
    m_lastFrameId = frameId;

    if(cmd.GetFrameId() != frameId || !cmd.IsRenderPassOpen() || m_frames.size() != m_device->GetFrameContextCount()
       || pass.renderArea.extent.width == 0 || pass.renderArea.extent.height == 0)
    {
        SPARK_LOG_ERROR("Renderer requires the current frame's open pass and a valid render area and frame slot.");
        return false;
    }

    const auto& frame = m_frames[frameId % m_frames.size()];
    if(!frame.camera->WriteHostData(0, std::as_bytes(std::span{&view.viewProjection, 1})))
        return false;

    const rhi::GraphicsPipelineDesc pipelineDesc{
        .vertexSpirv      = m_vertexSpirv,
        .fragmentSpirv    = m_fragmentSpirv,
        .vertexEntry      = "VSMain",
        .fragmentEntry    = "PSMain",
        .topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        .cullMode         = VK_CULL_MODE_NONE,
        .depthTestEnable  = true,
        .depthWriteEnable = true,
        .vertexBindings   = std::span{&kVertexBinding, 1},
        .vertexAttributes = kVertexAttributes,
        .pipelineLayout   = m_pipelineLayout,
    };
    auto pipeline = m_device->RequestGraphicsPipeline(pass, pipelineDesc);
    if(!pipeline || !cmd.BindGraphicsPipeline(*pipeline) || !cmd.SetViewportAndScissor(pass.renderArea)
       || !cmd.BindDescriptorSet(0, *frame.set))
        return false;

    const auto root  = scene.GetRootNode();
    const auto query = scene.GetWorld().query<const scene::NodeComponent, const MeshComponent>();
    if(!query)
        return false;

    // A matching predicate terminates the query at the first recording error.
    const auto failed = query.find([&](flecs::entity entity, const scene::NodeComponent& node, const MeshComponent& mesh) {
        if(!node.node || !mesh.mesh || &node.node->GetScene() != &scene)
        {
            SPARK_LOG_ERROR("Entity {} has an empty Mesh or Node, or a Node owned by another Scene.", entity.id());
            return true;
        }

        const scene::Node* top = node.node.Get();
        while(top->GetParent())
            top = top->GetParent();
        if(top != root.Get())
            return false;
        return !DrawMesh(cmd, *mesh.mesh, node.node->GetWorldTransform());
    });
    return !failed;
}

}  // namespace spark::render
