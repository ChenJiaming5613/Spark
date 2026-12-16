#pragma once

#include <span>

#include "mesh_data.h"
#include "transform.h"

namespace spark::scene {

class MeshStorage;

struct PrefabNodeData
{
    std::string        name;
    TransformComponent local{};
    uint32_t           parent = InvalidIndex;
    uint32_t           mesh   = InvalidIndex;
};

struct PrefabData
{
    std::vector<MeshData>       meshes;
    std::vector<PrefabNodeData> nodes;
};

// May be discarded immediately after instantiation. The storage must outlive its use.
class Prefab
{
public:
    [[nodiscard]] std::span<const MeshID>         GetMeshes() const { return m_meshes; }
    [[nodiscard]] std::span<const PrefabNodeData> GetNodes() const { return m_nodes; }

private:
    friend class SceneSystem;
    friend class Scene;
    const MeshStorage*          m_owner = nullptr;
    std::vector<MeshID>         m_meshes;
    std::vector<PrefabNodeData> m_nodes;
};

}  // namespace spark::scene
