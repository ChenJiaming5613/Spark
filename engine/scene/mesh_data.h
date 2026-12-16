#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace spark::scene {

struct Vertex
{
    glm::vec3 position{0.f};
    glm::vec3 normal{0.f, 1.f, 0.f};
    glm::vec4 tangent{1.f, 0.f, 0.f, 1.f};
    glm::vec2 texCoord{0.f};
    glm::vec4 color{1.f};
};

struct SubMesh
{
    uint32_t firstIndex   = 0;
    uint32_t indexCount   = 0;
    int32_t  vertexOffset = 0;
    uint32_t materialSlot = 0;
};

struct MeshData
{
    std::string           name;
    std::vector<Vertex>   vertices;
    std::vector<uint32_t> indices;
    std::vector<SubMesh>  subMeshes;
};

inline constexpr uint32_t InvalidIndex = UINT32_MAX;

struct MeshID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const MeshID&) const = default;
};

}  // namespace spark::scene
