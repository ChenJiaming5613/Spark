#include "render_system.h"
#include "render_scene.h"

#include <array>
#include <cstddef>
#include <utility>

#include "base/log.h"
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

constexpr VkVertexInputAttributeDescription kNormalAttributes[]{
    kVertexAttributes[0],
    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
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

constexpr VkVertexInputAttributeDescription kUnlitAttributes[]{
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
    {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, color)},
    {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, texCoord)},
};
}  // namespace

RenderSystem::RenderSystem()  = default;
RenderSystem::~RenderSystem() = default;

bool RenderSystem::Init(rhi::Device& device)
{
    if(m_device == &device)
        return true;
    if(m_device || device.GetFrameContextCount() == 0)
    {
        SPARK_LOG_ERROR("RenderSystem initialization requires a valid Device and cannot change Device.");
        return false;
    }

    std::vector<uint32_t> vertexSpirv, fragmentSpirv;
    if(!ReadShader("shaders/default_VSMain.vert.spv", vertexSpirv) || !ReadShader("shaders/default_PSMain.frag.spv", fragmentSpirv))
        return false;

    const auto* layout = device.RequestDescriptorSetLayout(std::span{&kCameraBinding, 1});
    if(!layout)
        return false;
    constexpr VkDescriptorSetLayoutBinding tex{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    const auto* material = device.RequestDescriptorSetLayout(std::span{&tex, 1});
    if(!material)
        return false;
    const std::array              setLayouts{layout, material};
    constexpr VkPushConstantRange ranges[]{kModelRange, {VK_SHADER_STAGE_FRAGMENT_BIT, 64, 16}};
    m_sampler = device.CreateSampler({VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_REPEAT});
    if(!m_sampler)
        return false;
    const auto* pipelineLayout = device.RequestPipelineLayout(setLayouts, ranges);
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

    m_debugLayout = device.RequestPipelineLayout(std::span{&layout, 1}, std::span{&kModelRange, 1});
    if(!m_debugLayout)
        return false;
    m_vertexSpirv    = std::move(vertexSpirv);
    m_fragmentSpirv  = std::move(fragmentSpirv);
    m_frames         = std::move(frames);
    m_pipelineLayout = pipelineLayout;
    m_device         = &device;
    return true;
}

bool RenderSystem::Render(rhi::CommandBuffer& cmd, const rhi::RenderPassInfo& pass, const RenderView& view)
{
    if(!m_device || cmd.GetDevice() != m_device || m_failedStaging)
    {
        SPARK_LOG_ERROR("RenderSystem is unavailable for the command buffer's Device.");
        return false;
    }
    const auto frameId = m_device->GetFrameId();
    if(m_hasRendered && m_lastFrameId == frameId)
    {
        SPARK_LOG_ERROR("RenderSystem accepts only one Render call per frame.");
        return false;
    }
    m_hasRendered = true;
    m_lastFrameId = frameId;

    if(cmd.GetFrameId() != frameId || !cmd.IsRenderPassOpen() || m_frames.size() != m_device->GetFrameContextCount()
       || pass.renderArea.extent.width == 0 || pass.renderArea.extent.height == 0)
    {
        SPARK_LOG_ERROR("RenderSystem requires the current frame's open pass and a valid render area and frame slot.");
        return false;
    }

    if(!m_renderScene)
        return true;
    const auto& frame = m_frames[frameId % m_frames.size()];
    if(!frame.camera->WriteHostData(0, std::as_bytes(std::span{&view.viewProjection, 1})))
        return false;

    const bool normals = view.shadingMode == ShadingMode::WorldNormal;
    if(normals && m_normalVS.empty())
    {
        std::vector<uint32_t> vs, ps;
        if(!ReadShader("shaders/normal_VSMain.vert.spv", vs) || !ReadShader("shaders/normal_PSMain.frag.spv", ps))
            return false;
        m_normalVS = std::move(vs);
        m_normalPS = std::move(ps);
    }
    const bool unlit  = view.shadingMode == ShadingMode::Unlit;
    bool       encode = false;
    if(unlit)
    {
        if(!pass.colorAttachments[0])
            return false;
        auto format = pass.colorAttachments[0]->GetImage().GetFormat();
        encode      = (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_B8G8R8A8_UNORM)
                      && pass.colorAttachments[0] == &m_device->GetBackbufferImageView();
        if(m_unlitVS.empty())
        {
            std::vector<uint32_t> vs, ps, srgb;
            if(!ReadShader("shaders/unlit_VSMain.vert.spv", vs) || !ReadShader("shaders/unlit_PSMain.frag.spv", ps)
               || !ReadShader("shaders/unlit_PSMain.srgb.frag.spv", srgb))
                return false;
            m_unlitVS  = std::move(vs);
            m_unlitPS  = std::move(ps);
            m_encodePS = std::move(srgb);
        }
    }
    const rhi::GraphicsPipelineDesc pipelineDesc{
        .vertexSpirv      = unlit   ? m_unlitVS :
                            normals ? m_normalVS :
                                      m_vertexSpirv,
        .fragmentSpirv    = unlit   ? (encode ? m_encodePS : m_unlitPS) :
                            normals ? m_normalPS :
                                      m_fragmentSpirv,
        .vertexEntry      = "VSMain",
        .fragmentEntry    = "PSMain",
        .topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        .cullMode         = VK_CULL_MODE_NONE,
        .depthTestEnable  = true,
        .depthWriteEnable = true,
        .vertexBindings   = std::span{&kVertexBinding, 1},
        .vertexAttributes = unlit   ? std::span<const VkVertexInputAttributeDescription>{kUnlitAttributes} :
                            normals ? std::span{kNormalAttributes} :
                                      std::span{kVertexAttributes},
        .pipelineLayout   = unlit ? m_pipelineLayout : m_debugLayout,
    };
    auto pipeline = m_device->RequestGraphicsPipeline(pass, pipelineDesc);
    if(!pipeline || !cmd.BindGraphicsPipeline(*pipeline) || !cmd.SetViewportAndScissor(pass.renderArea)
       || !cmd.BindDescriptorSet(0, *frame.set))
        return false;

    const auto& storage = m_renderScene->m_scene.GetResourceStorage();
    const auto  failed  = m_renderScene->m_meshQuery.find(
        [&](flecs::entity entity, const scene::WorldTransformComponent& world, const scene::MeshComponent& component) {
            auto id = component.mesh;
            if(id.index >= m_renderScene->m_meshes.size())
            {
                SPARK_LOG_ERROR("Entity {} references an unloaded mesh {}", entity.id(), id.index);
                return true;
            }
            const auto& mesh = *m_renderScene->m_meshes[id.index];
            if(!cmd.BindVertexBuffer(0, mesh.GetVertexBuffer(), 0)
               || !cmd.BindIndexBuffer(mesh.GetIndexBuffer(), 0, mesh.GetIndexType())
               || !cmd.PushConstants(VK_SHADER_STAGE_VERTEX_BIT, 0, std::as_bytes(std::span{&world.matrix, 1})))
                return true;
            const auto& slots = storage.GetMesh(id)->materials;
            for(const auto& segment : mesh.GetSubMeshes())
            {
                if(unlit)
                {
                    // Slots and resource IDs were validated before publication and cannot change while loaded.
                    const auto      material = slots.empty() ? scene::MaterialID{} : slots[segment.materialSlot];
                    const auto*     gpu    = material.IsValid() ? &m_renderScene->m_materials[material.index] : nullptr;
                    const glm::vec4 factor = gpu ? gpu->baseColorFactor : glm::vec4{1.f};
                    if(!cmd.BindDescriptorSet(1, *(gpu ? gpu->set : m_defaultSet))
                       || !cmd.PushConstants(VK_SHADER_STAGE_FRAGMENT_BIT, 64, std::as_bytes(std::span{&factor, 1})))
                        return true;
                }
                if(!cmd.DrawIndexed(segment.indexCount, 1, segment.firstIndex, segment.vertexOffset, 0))
                    return true;
            }
            return false;
        });
    return !failed;
}
}  // namespace spark::render
