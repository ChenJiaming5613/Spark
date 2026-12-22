#include "gltf_importer.h"
#include "dds_loader.h"
#include "base/log.h"

#include "scene/scene_components.h"
#include <mikktspace.h>
#include <numeric>
#include "utils/file.h"

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <algorithm>
#include <cassert>
#include <climits>
#include <cmath>
#include <cstring>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "math/math.h"

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

namespace spark::asset {
namespace {

constexpr std::string_view kBase64Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
bool                       DecomposeTransform(const cgltf_float* matrix, scene::TransformComponent& out)
{
    math::mat4 transform;
    for(size_t column = 0; column < 4; ++column)
        for(size_t row = 0; row < 4; ++row)
            transform[column][row] = matrix[column * 4 + row];

    const math::vec3 columns[3] = {math::vec3(transform[0]), math::vec3(transform[1]), math::vec3(transform[2])};
    math::vec3       scale{math::length(columns[0]), math::length(columns[1]), math::length(columns[2])};
    math::mat3       rotation(1.f);
    int              present = 0, missing = 0, known = 0;
    for(int i = 0; i < 3; ++i)
    {
        if(!std::isfinite(scale[i]))
            return false;
        if(scale[i] > 0)
        {
            rotation[i] = columns[i] / scale[i];
            known       = i;
            ++present;
        }
        else
            missing = i;
    }
    // A collapsed axis has no unique rotation. Complete a right-handed basis,
    // then verify that it reconstructs the original affine matrix.
    if(present == 1)
    {
        const auto axis           = std::abs(rotation[known].x) < 0.9f ? math::vec3(1, 0, 0) : math::vec3(0, 1, 0);
        rotation[(known + 1) % 3] = math::normalize(math::cross(rotation[known], axis));
        missing                   = (known + 2) % 3;
    }
    if(present == 1 || present == 2)
        rotation[missing] = math::cross(rotation[(missing + 1) % 3], rotation[(missing + 2) % 3]);
    if(math::determinant(rotation) < 0.0F)
    {
        scale.x     = -scale.x;
        rotation[0] = -rotation[0];
    }

    out.translation    = math::vec3(transform[3]);
    out.rotation       = math::normalize(math::quat_cast(rotation));
    out.scale          = scale;
    const auto rebuilt = scene::CalcTRSMatrix(out);
    for(int col = 0; col < 4; ++col)
        for(int row = 0; row < 4; ++row)
            if(!std::isfinite(rebuilt[col][row]) || !std::isfinite(transform[col][row])
               || std::abs(rebuilt[col][row] - transform[col][row]) > 1e-5f * std::max(1.f, std::abs(transform[col][row])))
                return false;
    return true;
}

int HexValue(char c)
{
    if(c >= '0' && c <= '9')
        return c - '0';
    if(c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if(c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

// Percent-decodes a glTF URI. Returns nullopt on malformed escapes or NUL.
std::optional<std::string> DecodeUri(std::string_view uri)
{
    std::string decoded;
    decoded.reserve(uri.size());
    for(size_t i = 0; i < uri.size(); ++i)
    {
        if(uri[i] != '%')
        {
            decoded += uri[i];
            continue;
        }
        if(uri.size() - i < 3)
            return std::nullopt;
        const int high = HexValue(uri[i + 1]);
        const int low  = HexValue(uri[i + 2]);
        if(high < 0 || low < 0)
            return std::nullopt;
        decoded += static_cast<char>(high * 16 + low);
        i += 2;
    }
    if(decoded.find('\0') != std::string::npos)
        return std::nullopt;
    return decoded;
}

// Resolves a decoded, relative URI against the directory of `model`.
std::optional<std::string> ResolveUri(std::string_view model, std::string_view uri)
{
    if(uri.find('\\') != uri.npos || uri == ".." || uri.starts_with("../") || uri.ends_with("/..") || uri.find("/../") != uri.npos)
        return std::nullopt;
    if(uri.empty() || uri.front() == '/' || uri.front() == '\\' || uri.find(':') != std::string::npos)
        return std::nullopt;

    std::vector<std::string_view> segments;
    const auto                    addSegments = [&segments](std::string_view path) {
        while(!path.empty())
        {
            const auto separator = path.find('/');
            const auto segment   = path.substr(0, separator);
            if(!segment.empty() && segment != "." && segment != "..")
                segments.push_back(segment);
            if(separator == path.npos)
                break;
            path.remove_prefix(separator + 1);
        }
    };

    const auto slash = model.rfind('/');
    if(slash != model.npos)
        addSegments(model.substr(0, slash));
    addSegments(uri);
    if(segments.empty())
        return std::nullopt;

    std::string result;
    for(auto segment : segments)
    {
        if(!result.empty())
            result += '/';
        result += segment;
    }
    return result;
}

std::optional<std::vector<uint8_t>> DecodeBase64(std::string_view input)
{
    if(input.empty() || input.size() % 4 != 0)
        return std::nullopt;
    const size_t         padding = input.ends_with("==") ? 2 : (input.ends_with('=') ? 1 : 0);
    const size_t         size    = input.size() / 4 * 3 - padding;
    std::vector<uint8_t> output;
    output.reserve(size);

    uint32_t bits    = 0;
    unsigned pending = 0;
    for(char c : input.substr(0, input.size() - padding))
    {
        const auto digit = kBase64Alphabet.find(c);
        if(digit == kBase64Alphabet.npos)
            return std::nullopt;
        bits = (bits << 6) | static_cast<uint32_t>(digit);
        pending += 6;
        if(pending >= 8)
        {
            pending -= 8;
            output.push_back(static_cast<uint8_t>(bits >> pending));
        }
    }
    if(output.size() != size || (bits & ((1u << pending) - 1u)) != 0)
        return std::nullopt;
    return output;
}

std::optional<std::vector<uint8_t>> DataUriBytes(std::string_view uri, std::string_view mime)
{
    const std::string prefix = std::string("data:") + std::string(mime) + ";base64,";
    if(!uri.starts_with(prefix))
        return std::nullopt;
    return DecodeBase64(uri.substr(prefix.size()));
}

bool ReadBuffers(const char* path, cgltf_data& data, std::vector<std::vector<uint8_t>>& buffers)
{
    buffers.resize(data.buffers_count);
    for(size_t i = 0; i < data.buffers_count; ++i)
    {
        auto& buffer = data.buffers[i];
        if(!buffer.uri)
        {
            if(i != 0 || data.file_type != cgltf_file_type_glb || !data.bin || data.bin_size < buffer.size || buffer.size == 0)
                return false;
            buffer.data             = const_cast<void*>(data.bin);
            buffer.data_free_method = cgltf_data_free_method_none;
            continue;
        }

        const auto uri = DecodeUri(buffer.uri);
        if(!uri)
            return false;
        if(uri->starts_with("data:"))
        {
            auto bytes = DataUriBytes(*uri, "application/octet-stream");
            if(!bytes)
                bytes = DataUriBytes(*uri, "application/gltf-buffer");
            if(!bytes)
                return false;
            buffers[i] = std::move(*bytes);
        }
        else
        {
            const auto resolved = ResolveUri(path, *uri);
            if(!resolved || !utils::ReadFile(resolved->c_str(), buffers[i]))
                return false;
        }
        if(buffer.size == 0 || buffers[i].size() < buffer.size)
            return false;
        buffer.data             = buffers[i].data();
        buffer.data_free_method = cgltf_data_free_method_none;
    }
    return true;
}

const cgltf_attribute* FindAttribute(const cgltf_primitive& primitive, cgltf_attribute_type type)
{
    for(size_t i = 0; i < primitive.attributes_count; ++i)
        if(primitive.attributes[i].type == type && primitive.attributes[i].index == 0)
            return &primitive.attributes[i];
    return nullptr;
}

// Check ranges before cgltf_validate, including arithmetic that could wrap on 32-bit devices.
bool ValidRanges(const cgltf_data& data)
{
    for(size_t i = 0; i < data.buffer_views_count; ++i)
    {
        const auto& v = data.buffer_views[i];
        if(!v.buffer || v.offset > v.buffer->size || v.size > v.buffer->size - v.offset)
            return false;
    }
    auto fits = [](const cgltf_buffer_view* v, size_t offset, size_t count, size_t stride, size_t width, size_t alignment) {
        return v && count && width && stride >= width && alignment && stride % alignment == 0 && offset <= v->size
               && (offset + v->offset) % alignment == 0 && width <= v->size - offset
               && count - 1 <= (v->size - offset - width) / stride;
    };
    for(size_t i = 0; i < data.accessors_count; ++i)
    {
        const auto&  a     = data.accessors[i];
        const size_t width = cgltf_calc_size(a.type, a.component_type);
        const size_t align = cgltf_component_size(a.component_type);
        if(!a.count || a.count > UINT32_MAX || !width
           || (a.buffer_view && !fits(a.buffer_view, a.offset, a.count, a.stride, width, align)))
            return false;
        if(!a.is_sparse)
            continue;
        const auto& s    = a.sparse;
        const auto  size = cgltf_component_size(s.indices_component_type);
        if((s.indices_component_type != cgltf_component_type_r_8u && s.indices_component_type != cgltf_component_type_r_16u
            && s.indices_component_type != cgltf_component_type_r_32u)
           || s.count > a.count || !fits(s.indices_buffer_view, s.indices_byte_offset, s.count, size, size, size)
           || !fits(s.values_buffer_view, s.values_byte_offset, s.count, width, width, align))
            return false;
        cgltf_accessor indices{};
        indices.buffer_view    = s.indices_buffer_view;
        indices.offset         = s.indices_byte_offset;
        indices.component_type = s.indices_component_type;
        indices.stride         = size;
        size_t previous        = 0;
        for(size_t j = 0; j < s.count; ++j)
        {
            size_t index = cgltf_accessor_read_index(&indices, j);
            if(index >= a.count || (j && index <= previous))
                return false;
            previous = index;
        }
    }
    return true;
}

// Sparse values are tightly packed even when the base view is interleaved.
template <class F>
bool ReadElements(cgltf_accessor a, F write)
{
    const bool sparse = a.is_sparse;
    a.is_sparse       = false;
    for(size_t i = 0; i < a.count; ++i)
        if(!write(a, i, i))
            return false;
    if(!sparse)
        return true;
    const auto&    s = a.sparse;
    cgltf_accessor indices{};
    indices.buffer_view    = s.indices_buffer_view;
    indices.component_type = s.indices_component_type;
    indices.stride         = cgltf_component_size(indices.component_type);
    indices.offset         = s.indices_byte_offset;
    a.buffer_view          = s.values_buffer_view;
    a.offset               = s.values_byte_offset;
    a.stride               = cgltf_calc_size(a.type, a.component_type);
    for(size_t i = 0; i < s.count; ++i)
        if(!write(a, i, cgltf_accessor_read_index(&indices, i)))
            return false;
    return true;
}

struct PrimitiveStreams
{
    std::vector<math::vec3> positions;
    std::vector<math::vec3> normals;
    std::vector<math::vec4> tangents;
    std::vector<math::vec2> texCoords;
    std::vector<math::vec4> colors;
};

template <typename T>
void ExpandStream(std::vector<T>& stream, const std::vector<uint32_t>& indices)
{
    if(stream.empty())
        return;
    std::vector<T> expanded;
    expanded.reserve(indices.size());
    for(auto index : indices)
        expanded.push_back(stream[index]);
    stream = std::move(expanded);
}

template <typename T>
void AppendOptionalStream(std::vector<T>& dst, const std::vector<T>& src, size_t existingVertices, size_t addedVertices, const T& fallback)
{
    if(dst.empty() && src.empty())
        return;
    if(dst.empty())
        dst.assign(existingVertices, fallback);
    if(src.empty())
        dst.insert(dst.end(), addedVertices, fallback);
    else
        dst.insert(dst.end(), src.begin(), src.end());
}

// MikkTSpace writes per corner. Expand before generation to preserve UV seams and handedness.
bool GenerateTangents(PrimitiveStreams& streams, std::vector<uint32_t>& indices)
{
    if(indices.size() > INT_MAX || streams.normals.empty() || streams.texCoords.empty())
        return false;

    ExpandStream(streams.positions, indices);
    ExpandStream(streams.normals, indices);
    ExpandStream(streams.texCoords, indices);
    ExpandStream(streams.colors, indices);
    streams.tangents.assign(indices.size(), math::vec4{1.F, 0.F, 0.F, 1.F});

    const SMikkTSpaceInterface callbacks{
        .m_getNumFaces =
            [](const SMikkTSpaceContext* c) {
                return int(static_cast<PrimitiveStreams*>(c->m_pUserData)->positions.size() / 3);
            },
        .m_getNumVerticesOfFace = [](const SMikkTSpaceContext*, int) { return 3; },
        .m_getPosition =
            [](const SMikkTSpaceContext* c, float* out, int f, int v) {
                const auto& p = static_cast<PrimitiveStreams*>(c->m_pUserData)->positions[size_t(f) * 3 + size_t(v)];
                out[0]        = p.x;
                out[1]        = p.y;
                out[2]        = p.z;
            },
        .m_getNormal =
            [](const SMikkTSpaceContext* c, float* out, int f, int v) {
                const auto& n = static_cast<PrimitiveStreams*>(c->m_pUserData)->normals[size_t(f) * 3 + size_t(v)];
                out[0]        = n.x;
                out[1]        = n.y;
                out[2]        = n.z;
            },
        .m_getTexCoord =
            [](const SMikkTSpaceContext* c, float* out, int f, int v) {
                const auto& uv = static_cast<PrimitiveStreams*>(c->m_pUserData)->texCoords[size_t(f) * 3 + size_t(v)];
                out[0]         = uv.x;
                out[1]         = uv.y;
            },
        .m_setTSpaceBasic =
            [](const SMikkTSpaceContext* c, const float* t, float sign, int f, int v) {
                static_cast<PrimitiveStreams*>(c->m_pUserData)->tangents[size_t(f) * 3 + size_t(v)] = {t[0], t[1], t[2], sign};
            },
    };
    auto               interface = callbacks;
    SMikkTSpaceContext context{&interface, &streams};
    const bool         generated = genTangSpaceDefault(&context);
    size_t             fallback  = 0;
    for(size_t i = 0; i < streams.tangents.size(); ++i)
    {
        const auto& normal = streams.normals[i];
        const auto  t      = math::vec3(streams.tangents[i]);
        const float length = math::length(math::cross(normal, t));
        if(!generated || !std::isfinite(length) || length <= 1e-8F)
        {
            const auto axis     = std::abs(normal.x) < 0.9F ? math::vec3(1, 0, 0) : math::vec3(0, 1, 0);
            streams.tangents[i] = math::vec4(math::normalize(math::cross(axis, normal)), 1.F);
            ++fallback;
        }
    }
    if(fallback)
        SPARK_LOG_WARN("Used fallback tangent for {} glTF corners", fallback);
    std::iota(indices.begin(), indices.end(), 0u);
    return true;
}

bool AppendPrimitive(const cgltf_primitive& p, scene::GeometryData& geometry, scene::MeshData& mesh)
{
    if(p.type != cgltf_primitive_type_triangles || p.targets_count || p.has_draco_mesh_compression)
        return false;
    const auto* position = FindAttribute(p, cgltf_attribute_type_position);
    if(!position || !position->data || position->data->component_type != cgltf_component_type_r_32f)
        return false;
    const auto count      = position->data->count;
    const auto n          = p.indices ? p.indices->count : count;
    const bool hasNormals = FindAttribute(p, cgltf_attribute_type_normal) != nullptr;
    if(!count || !n || n % 3 || geometry.positions.size() > INT32_MAX || n > UINT32_MAX - geometry.indices.size()
       || (hasNormals ? count : n) > UINT32_MAX - geometry.positions.size())
        return false;

    PrimitiveStreams streams;
    auto read = [&]<typename Vec>(cgltf_attribute_type type, std::vector<Vec>& target, int width, Vec defaultValue,
                                  bool allowNonFinite = false) {
        const auto* attr = FindAttribute(p, type);
        if(!attr)
            return true;
        const auto* a = attr->data;
        if(!a || a->count != count || (a->type != cgltf_type_vec2 && a->type != cgltf_type_vec3 && a->type != cgltf_type_vec4))
            return false;
        const bool normalized =
            (a->component_type == cgltf_component_type_r_8u || a->component_type == cgltf_component_type_r_16u)
            && a->normalized && (type == cgltf_attribute_type_color || type == cgltf_attribute_type_texcoord);
        if(!normalized && (a->component_type != cgltf_component_type_r_32f || a->normalized))
            return false;
        const int fields = int(cgltf_num_components(a->type));
        if(fields != width && !(type == cgltf_attribute_type_color && fields == 3))
            return false;
        target.assign(count, defaultValue);
        return ReadElements(*a, [&](const cgltf_accessor& src, size_t from, size_t to) {
            float values[4]{};
            if(!cgltf_accessor_read_float(&src, from, values, 4))
                return false;
            for(int i = 0; i < fields; ++i)
            {
                if(!allowNonFinite && !std::isfinite(values[i]))
                    return false;
                target[to][i] = values[i];
            }
            return true;
        });
    };

    if(!read(cgltf_attribute_type_position, streams.positions, 3, math::vec3{0.F})
       || !read(cgltf_attribute_type_normal, streams.normals, 3, math::vec3{0.F, 1.F, 0.F})
       || !read(cgltf_attribute_type_texcoord, streams.texCoords, 2, math::vec2{0.F})
       || !read(cgltf_attribute_type_color, streams.colors, 4, math::vec4{1.F})
       || (hasNormals && !read(cgltf_attribute_type_tangent, streams.tangents, 4, math::vec4{1.F, 0.F, 0.F, 1.F}, true)))
        return false;

    std::vector<uint32_t> indices(n);
    if(p.indices)
    {
        const auto t = p.indices->component_type;
        if(p.indices->type != cgltf_type_scalar
           || (t != cgltf_component_type_r_8u && t != cgltf_component_type_r_16u && t != cgltf_component_type_r_32u))
            return false;
        ReadElements(*p.indices, [&](const cgltf_accessor& src, size_t from, size_t to) {
            indices[to] = static_cast<uint32_t>(cgltf_accessor_read_index(&src, from));
            return true;
        });
    }
    else
        for(size_t i = 0; i < n; ++i)
            indices[i] = static_cast<uint32_t>(i);
    for(auto i : indices)
        if(i >= count)
            return false;

    if(hasNormals)
    {
        for(auto& normal : streams.normals)
        {
            const float length = math::length(normal);
            if(!std::isfinite(length) || length <= 0)
                return false;
            normal /= length;
        }
    }
    else
    {
        ExpandStream(streams.positions, indices);
        ExpandStream(streams.texCoords, indices);
        ExpandStream(streams.colors, indices);
        streams.normals.resize(n);
        for(size_t i = 0; i < n; i += 3)
        {
            const auto& a      = streams.positions[i];
            const auto  cross  = math::cross(streams.positions[i + 1] - a, streams.positions[i + 2] - a);
            const float length = math::length(cross);
            if(!std::isfinite(length))
                return false;
            const auto normal  = length > 0.F ? cross / length : math::vec3(0, 1, 0);
            streams.normals[i] = streams.normals[i + 1] = streams.normals[i + 2] = normal;
        }
        std::iota(indices.begin(), indices.end(), 0u);
    }

    const bool  hasUV    = !streams.texCoords.empty();
    const auto* material = p.material;
    if(!hasUV && material
       && (material->pbr_metallic_roughness.base_color_texture.texture
           || material->pbr_metallic_roughness.metallic_roughness_texture.texture || material->normal_texture.texture
           || material->occlusion_texture.texture || material->emissive_texture.texture))
        return false;

    const bool hasTangents        = hasNormals && !streams.tangents.empty();
    size_t     degenerateTangents = 0;
    if(hasTangents)
    {
        for(size_t i = 0; i < streams.tangents.size(); ++i)
        {
            const auto& tangent = streams.tangents[i];
            const bool  finite  = std::isfinite(tangent.x) && std::isfinite(tangent.y) && std::isfinite(tangent.z)
                                  && std::isfinite(tangent.w);
            if(!finite || (tangent.w != 1.F && tangent.w != -1.F))
            {
                ++degenerateTangents;
                continue;
            }
            const float crossLength = math::length(math::cross(streams.normals[i], math::vec3(tangent)));
            if(!std::isfinite(crossLength) || crossLength <= 1e-8F)
                ++degenerateTangents;
        }
        if(degenerateTangents)
        {
            if(!hasUV)
                return false;
            SPARK_LOG_WARN("Regenerating glTF primitive tangents with MikkTSpace ({} degenerate source tangents)", degenerateTangents);
        }
    }
    if(hasUV && (!hasTangents || degenerateTangents) && !GenerateTangents(streams, indices))
        return false;

    const size_t existingVertices = geometry.positions.size();
    const size_t addedVertices    = streams.positions.size();
    if(addedVertices > UINT32_MAX - existingVertices)
        return false;

    mesh.firstIndex   = uint32_t(geometry.indices.size());
    mesh.indexCount   = uint32_t(n);
    mesh.vertexOffset = int32_t(existingVertices);

    geometry.positions.insert(geometry.positions.end(), streams.positions.begin(), streams.positions.end());
    AppendOptionalStream(geometry.normals, streams.normals, existingVertices, addedVertices, math::vec3{0.F, 1.F, 0.F});
    AppendOptionalStream(geometry.tangents, streams.tangents, existingVertices, addedVertices, math::vec4{1.F, 0.F, 0.F, 1.F});
    AppendOptionalStream(geometry.texCoords, streams.texCoords, existingVertices, addedVertices, math::vec2{0.F});
    AppendOptionalStream(geometry.colors, streams.colors, existingVertices, addedVertices, math::vec4{1.F});
    geometry.indices.insert(geometry.indices.end(), indices.begin(), indices.end());
    return true;
}

bool ReadTransform(const cgltf_node& node, scene::TransformComponent& local)
{
    if(node.has_matrix)
        return DecomposeTransform(node.matrix, local);
    for(int i = 0; i < 3; ++i)
    {
        if(!std::isfinite(node.translation[i]) || !std::isfinite(node.scale[i]))
            return false;
        local.translation[i] = node.translation[i];
        local.scale[i]       = node.scale[i];
    }
    const auto* q = node.rotation;
    math::quat  rotation(q[3], q[0], q[1], q[2]);
    const auto  length = math::length(rotation);
    if(!std::isfinite(length) || length <= 0)
        return false;
    local.rotation = rotation / length;
    return true;
}

struct ImportedNode
{
    std::string               name;
    scene::TransformComponent local{};
    uint32_t                  parent   = scene::InvalidIndex;
    uint32_t                  geometry = scene::InvalidIndex;
};

bool ReadImage(const char* path, const cgltf_image& image, bool allowDdsFallback, scene::TextureData& out)
{
    std::vector<uint8_t> bytes;
    const uint8_t*       encoded = nullptr;
    size_t               size    = 0;
    if(image.buffer_view)
    {
        // ValidRanges has checked every view against the actual loaded buffer.
        const auto& v = *image.buffer_view;
        if(image.uri || !v.buffer->data || !v.size)
            return false;
        encoded = static_cast<const uint8_t*>(v.buffer->data) + v.offset;
        size    = v.size;
    }
    else
    {
        if(!image.uri)
            return false;
        auto uri = DecodeUri(image.uri);
        if(!uri)
            return false;
        if(uri->starts_with("data:"))
        {
            auto decoded = DataUriBytes(*uri, "image/png");
            if(!decoded)
                decoded = DataUriBytes(*uri, "image/jpeg");
            if(!decoded)
                decoded = DataUriBytes(*uri, "image/vnd-ms.dds");
            if(!decoded)
                return false;
            bytes = std::move(*decoded);
        }
        else
        {
            auto resolved = ResolveUri(path, *uri);
            if(!resolved)
                return false;
            if(!utils::ReadFile(resolved->c_str(), bytes))
            {
                bool loadedFallback = false;
                if(allowDdsFallback)
                {
                    const auto slash  = resolved->rfind('/');
                    const auto dot    = resolved->rfind('.');
                    const bool hasExt = dot != std::string::npos && (slash == std::string::npos || dot > slash);
                    if(hasExt && resolved->substr(dot) != ".dds")
                    {
                        std::string ddsPath = resolved->substr(0, dot) + ".dds";
                        loadedFallback      = utils::ReadFile(ddsPath.c_str(), bytes);
                    }
                }
                if(!loadedFallback)
                    return false;
            }
        }
        encoded = bytes.data();
        size    = bytes.size();
    }
    if(!size)
        return false;
    if(IsDDS({encoded, size}))
    {
        if(!DecodeDDS({encoded, size}, out))
            return false;
    }
    else
    {
        if(size > INT_MAX)
            return false;
        int                                                  w = 0, h = 0;
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load_from_memory(encoded, int(size), &w, &h, nullptr, STBI_rgb_alpha), stbi_image_free);
        if(!pixels || w <= 0 || h <= 0 || size_t(w) > SIZE_MAX / 4 / h)
            return false;
        out.width     = uint32_t(w);
        out.height    = uint32_t(h);
        out.mipLevels = 1;
        out.format    = scene::TextureFormat::RGBA8;
        out.pixels.assign(pixels.get(), pixels.get() + size_t(w) * h * 4);
    }
    if(image.name)
        out.name = image.name;
    return true;
}

// Parses {"source": <uint>} from a MSFT_texture_dds extension JSON blob.
bool ParseDdsExtensionSource(std::string_view json, size_t& outIndex)
{
    auto skipWs = [&](size_t& pos) {
        while(pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n'))
            ++pos;
    };
    const auto keyPos = json.find("\"source\"");
    if(keyPos == std::string_view::npos)
        return false;
    size_t pos = keyPos + 8;
    skipWs(pos);
    if(pos >= json.size() || json[pos] != ':')
        return false;
    ++pos;
    skipWs(pos);
    if(pos >= json.size() || json[pos] < '0' || json[pos] > '9')
        return false;
    size_t value = 0;
    while(pos < json.size() && json[pos] >= '0' && json[pos] <= '9')
    {
        const size_t digit = static_cast<size_t>(json[pos] - '0');
        if(value > (SIZE_MAX - digit) / 10)
            return false;
        value = value * 10 + digit;
        ++pos;
    }
    skipWs(pos);
    if(pos < json.size() && json[pos] != '}' && json[pos] != ',')
        return false;
    outIndex = value;
    return true;
}

const cgltf_image* ResolveTextureImage(const cgltf_data& gltf, const cgltf_texture& texture, bool& outValid, bool& outUsedDdsExt)
{
    outValid      = true;
    outUsedDdsExt = false;
    for(size_t i = 0; i < texture.extensions_count; ++i)
    {
        const auto& ext = texture.extensions[i];
        if(ext.name && std::strcmp(ext.name, "MSFT_texture_dds") == 0)
        {
            size_t sourceIndex = 0;
            if(!ext.data || !ParseDdsExtensionSource(ext.data, sourceIndex) || sourceIndex >= gltf.images_count)
            {
                outValid = false;
                return nullptr;
            }
            outUsedDdsExt = true;
            return &gltf.images[sourceIndex];
        }
    }
    return texture.image;
}

bool ReadSampler(const cgltf_sampler& src, scene::SamplerData& out)
{
    out = {};
    if(src.name)
        out.name = src.name;

    switch(static_cast<int>(src.mag_filter))
    {
        case 0:
        case 9729:  // LINEAR
            out.magFilter = scene::TextureFilter::Linear;
            break;
        case 9728:  // NEAREST
            out.magFilter = scene::TextureFilter::Nearest;
            break;
        default:
            return false;
    }

    switch(static_cast<int>(src.min_filter))
    {
        case 0:
        case 9987:  // LINEAR_MIPMAP_LINEAR
            out.minFilter  = scene::TextureFilter::Linear;
            out.mipmapMode = scene::TextureMipmapMode::Linear;
            break;
        case 9728:  // NEAREST
            out.minFilter  = scene::TextureFilter::Nearest;
            out.mipmapMode = scene::TextureMipmapMode::None;
            break;
        case 9729:  // LINEAR
            out.minFilter  = scene::TextureFilter::Linear;
            out.mipmapMode = scene::TextureMipmapMode::None;
            break;
        case 9984:  // NEAREST_MIPMAP_NEAREST
            out.minFilter  = scene::TextureFilter::Nearest;
            out.mipmapMode = scene::TextureMipmapMode::Nearest;
            break;
        case 9985:  // LINEAR_MIPMAP_NEAREST
            out.minFilter  = scene::TextureFilter::Linear;
            out.mipmapMode = scene::TextureMipmapMode::Nearest;
            break;
        case 9986:  // NEAREST_MIPMAP_LINEAR
            out.minFilter  = scene::TextureFilter::Nearest;
            out.mipmapMode = scene::TextureMipmapMode::Linear;
            break;
        default:
            return false;
    }

    const auto readWrap = [](int mode, scene::TextureWrapMode& wrap) {
        switch(mode)
        {
            case 0:
            case 10497:  // REPEAT
                wrap = scene::TextureWrapMode::Repeat;
                return true;
            case 33648:  // MIRRORED_REPEAT
                wrap = scene::TextureWrapMode::MirroredRepeat;
                return true;
            case 33071:  // CLAMP_TO_EDGE
                wrap = scene::TextureWrapMode::ClampToEdge;
                return true;
            default:
                return false;
        }
    };
    return readWrap(static_cast<int>(src.wrap_s), out.wrapU) && readWrap(static_cast<int>(src.wrap_t), out.wrapV);
}

// IDs here are local to this import until Publish remaps them into the destination.
struct ImportData
{
    struct ImportedGeometry
    {
        scene::GeometryData                     data;
        std::vector<scene::StaticMeshComponent> primitives;
    };
    std::string                                                             sceneName;
    std::vector<ImportedGeometry>                                           geometries;
    std::vector<ImportedNode>                                               nodes;
    std::vector<scene::MeshData>                                            meshes;
    std::vector<scene::TextureData>                                         textures;
    std::vector<scene::SamplerData>                                         samplers;
    std::vector<scene::MaterialData>                                        materials;
    std::array<std::unordered_map<const cgltf_image*, scene::TextureID>, 2> images;
    std::unordered_map<const cgltf_sampler*, scene::SamplerID>              mappedSamplers;
    std::unordered_map<const cgltf_material*, scene::MaterialID>            mappedMaterials;


    bool ReadMaterialData(const char* path, const cgltf_data& gltf, const cgltf_material& src, scene::MaterialData& material)
    {
        if(src.name)
            material.name = src.name;
        const auto&               pbr = src.pbr_metallic_roughness;
        const cgltf_texture_view  emptyView{};
        const cgltf_texture_view* baseColorView         = &pbr.base_color_texture;
        const cgltf_texture_view* metallicRoughnessView = &pbr.metallic_roughness_texture;

        if(src.has_pbr_metallic_roughness)
        {
            for(int i = 0; i < 4; ++i)
                material.baseColorFactor[i] = pbr.base_color_factor[i];
            material.metallicFactor  = pbr.metallic_factor;
            material.roughnessFactor = pbr.roughness_factor;
        }
        else if(src.has_pbr_specular_glossiness)
        {
            const auto& sg = src.pbr_specular_glossiness;
            for(int i = 0; i < 4; ++i)
                material.baseColorFactor[i] = sg.diffuse_factor[i];
            material.metallicFactor  = 0.F;
            material.roughnessFactor = 1.F - sg.glossiness_factor;
            baseColorView            = &sg.diffuse_texture;
            metallicRoughnessView    = &emptyView;
        }
        for(int i = 0; i < 3; ++i)
            material.emissiveFactor[i] = src.emissive_factor[i];
        material.normalScale       = src.normal_texture.texture ? src.normal_texture.scale : 1.F;
        material.occlusionStrength = src.occlusion_texture.texture ? src.occlusion_texture.scale : 1.F;
        switch(src.alpha_mode)
        {
            case cgltf_alpha_mode_mask:
                material.alphaMode = scene::AlphaMode::Mask;
                break;
            case cgltf_alpha_mode_blend:
                material.alphaMode = scene::AlphaMode::Blend;
                break;
            case cgltf_alpha_mode_opaque:
            default:
                material.alphaMode = scene::AlphaMode::Opaque;
                break;
        }
        material.alphaCutoff = src.alpha_cutoff;

        const std::array views{baseColorView, metallicRoughnessView, &src.normal_texture, &src.occlusion_texture, &src.emissive_texture};
        for(size_t i = 0; i < views.size(); ++i)
        {
            const auto& view = *views[i];
            if(!view.texture)
                continue;
            bool        imageValid = true;
            bool        usedDdsExt = false;
            const auto* image      = ResolveTextureImage(gltf, *view.texture, imageValid, usedDdsExt);
            if(!imageValid || !image || view.texcoord != 0 || view.has_transform || textures.size() >= scene::InvalidIndex)
                return false;
            const auto space          = scene::MaterialData::textureColorSpaces[i];
            auto&      cache          = images[size_t(space)];
            const auto [entry, fresh] = cache.try_emplace(image, scene::TextureID{uint32_t(textures.size())});
            if(fresh)
            {
                auto& texture = textures.emplace_back();
                if(!ReadImage(path, *image, usedDdsExt, texture))
                    return false;
                texture.colorSpace = space;
                if(!texture.IsValid())
                    return false;
            }
            material.*scene::MaterialData::textures[i] = entry->second;

            if(const auto* srcSampler = view.texture->sampler)
            {
                if(samplers.size() >= scene::InvalidIndex)
                    return false;
                const auto [sEntry, sFresh] =
                    mappedSamplers.try_emplace(srcSampler, scene::SamplerID{uint32_t(samplers.size())});
                if(sFresh && !ReadSampler(*srcSampler, samplers.emplace_back()))
                    return false;
                material.*scene::MaterialData::samplers[i] = sEntry->second;
            }
        }
        return true;
    }

    bool ReadMaterial(const char* path, const cgltf_data& gltf, const cgltf_material* src, scene::MaterialID& id)
    {
        if(src)
        {
            auto [it, added] = mappedMaterials.try_emplace(src, scene::MaterialID{uint32_t(materials.size())});
            id               = it->second;
            if(added && !ReadMaterialData(path, gltf, *src, materials.emplace_back()))
                return false;
        }
        return true;
    }

    bool Validate(const scene::Scene& dest) const
    {
        const auto& storage = dest.GetResourceStorage();
        if(geometries.size() > scene::InvalidIndex - storage.GetGeometryCount()
           || textures.size() > scene::InvalidIndex - storage.GetTextureCount()
           || samplers.size() > scene::InvalidIndex - storage.GetSamplerCount()
           || materials.size() > scene::InvalidIndex - storage.GetMaterialCount()
           || meshes.size() > scene::InvalidIndex - storage.GetMeshCount())
            return false;

        for(const auto& texture : textures)
            if(!texture.IsValid())
                return false;
        for(const auto& sampler : samplers)
            if(!sampler.IsValid())
                return false;
        for(const auto& material : materials)
        {
            if(!material.IsValid())
                return false;
            for(size_t i = 0; i < scene::MaterialData::textures.size(); ++i)
            {
                const auto id = material.*scene::MaterialData::textures[i];
                if(id.IsValid()
                   && (id.index >= textures.size() || textures[id.index].colorSpace != scene::MaterialData::textureColorSpaces[i]))
                    return false;
                const auto samplerId = material.*scene::MaterialData::samplers[i];
                if(samplerId.IsValid() && (!id.IsValid() || samplerId.index >= samplers.size()))
                    return false;
            }
        }
        for(const auto& geometry : geometries)
        {
            if(!geometry.data.IsValid() || geometry.primitives.empty())
                return false;
            for(const auto& binding : geometry.primitives)
                if(binding.mesh.index >= meshes.size()
                   || (binding.material.IsValid() && binding.material.index >= materials.size()))
                    return false;
        }
        for(const auto& mesh : meshes)
            if(mesh.geometry.index >= geometries.size() || !mesh.IsValid(geometries[mesh.geometry.index].data))
                return false;

        // Parent-first order guarantees all parent handles exist and excludes cycles.
        uint64_t entityCount = 1;  // Synthetic root.
        for(size_t i = 0; i < nodes.size(); ++i)
        {
            const auto& node = nodes[i];
            if(node.parent != scene::InvalidIndex && node.parent >= i)
                return false;
            ++entityCount;
            if(node.geometry != scene::InvalidIndex)
            {
                if(node.geometry >= geometries.size())
                    return false;
                const auto count = geometries[node.geometry].primitives.size();
                if(count > 1)
                    entityCount += count;
            }
            if(entityCount > scene::InvalidIndex)
                return false;
        }
        return true;
    }

    // Validated IDs are local until remapped. No concurrent writes to Scene are allowed.
    flecs::entity Publish(scene::Scene& dest) &&
    {
        auto&                          storage = dest.GetResourceStorage();
        std::vector<scene::TextureID>  textureIDs;
        std::vector<scene::SamplerID>  samplerIDs;
        std::vector<scene::MaterialID> materialIDs;
        std::vector<scene::MeshID>     meshIDs;
        std::vector<flecs::entity>     entities;
        std::vector<scene::GeometryID> geometryIDs;
        geometryIDs.reserve(geometries.size());
        textureIDs.reserve(textures.size());
        samplerIDs.reserve(samplers.size());
        materialIDs.reserve(materials.size());
        meshIDs.reserve(meshes.size());
        entities.reserve(nodes.size());

        // Check the destination root through Scene before publishing any resource.
        auto root = dest.CreateEntity();
        if(!root)
            return {};
        if(!sceneName.empty())
            (void)dest.SetEntityName(root, sceneName);

        for(auto& geometry : geometries)
        {
            geometryIDs.push_back(storage.AddGeometry(std::move(geometry.data)));
            assert(geometryIDs.back().IsValid());
        }
        for(auto& texture : textures)
        {
            textureIDs.push_back(storage.AddTexture(std::move(texture)));
            assert(textureIDs.back().IsValid());
        }
        for(auto& sampler : samplers)
        {
            samplerIDs.push_back(storage.AddSampler(std::move(sampler)));
            assert(samplerIDs.back().IsValid());
        }
        for(auto& material : materials)
        {
            for(auto slot : scene::MaterialData::textures)
            {
                auto& texture = material.*slot;
                if(texture.IsValid())
                    texture = textureIDs[texture.index];
            }
            for(auto slot : scene::MaterialData::samplers)
            {
                auto& sampler = material.*slot;
                if(sampler.IsValid())
                    sampler = samplerIDs[sampler.index];
            }
            materialIDs.push_back(storage.AddMaterial(std::move(material)));
            assert(materialIDs.back().IsValid());
        }
        for(auto& mesh : meshes)
        {
            mesh.geometry = geometryIDs[mesh.geometry.index];
            meshIDs.push_back(storage.AddMesh(std::move(mesh)));
            assert(meshIDs.back().IsValid());
        }
        for(const auto& node : nodes)
        {
            auto e = dest.CreateEntity(node.parent == scene::InvalidIndex ? root : entities[node.parent]);
            assert(e);
            e.set(node.local);
            if(!node.name.empty())
                (void)dest.SetEntityName(e, node.name);
            if(node.geometry != scene::InvalidIndex)
            {
                const auto& primitives = geometries[node.geometry].primitives;
                for(size_t primIndex = 0; primIndex < primitives.size(); ++primIndex)
                {
                    auto binding = primitives[primIndex];
                    binding.mesh = meshIDs[binding.mesh.index];
                    if(binding.material.IsValid())
                        binding.material = materialIDs[binding.material.index];
                    auto target = primitives.size() == 1 ? e : dest.CreateEntity(e);
                    assert(target);
                    target.set(binding);
                    if(primitives.size() > 1)
                    {
                        const auto* meshData = storage.GetMesh(binding.mesh);
                        const std::string base = (meshData && !meshData->name.empty()) ? meshData->name : std::string("Primitive");
                        (void)dest.SetEntityName(target, base + "_" + std::to_string(primIndex));
                    }
                }
            }
            entities.push_back(e);
        }
        return root;
    }
};

bool LoadGLTF(const char* path, const GLTFImportOptions& options, ImportData& result)
{
    auto fail = [&](const char* reason) {
        SPARK_LOG_ERROR("glTF '{}': {}", path ? path : "", reason);
        return false;
    };
    std::vector<uint8_t>              file;
    std::vector<std::vector<uint8_t>> buffers;
    if(!path || !*path || !utils::ReadFile(path, file) || file.empty() || file.size() > INT_MAX)
        return fail("read failed");
    cgltf_data*         parsed = nullptr;
    const cgltf_options config{};
    if(cgltf_parse(&config, file.data(), file.size(), &parsed) != cgltf_result_success)
        return fail("parse failed");
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(parsed, cgltf_free);
    if(!data->asset.version || std::strcmp(data->asset.version, "2.0") || data->extensions_required_count)
        return fail("unsupported version or required extension");
    if(!ReadBuffers(path, *data, buffers) || !ValidRanges(*data) || cgltf_validate(data.get()) != cgltf_result_success)
        return fail("invalid buffer or glTF structure");
    if(data->animations_count)
        SPARK_LOG_WARN("Ignoring animation channels in '{}'", path);
    if(!data->scenes_count || (options.sceneIndex != scene::InvalidIndex && options.sceneIndex >= data->scenes_count))
        return fail("invalid scene index");
    const auto& selected = options.sceneIndex != scene::InvalidIndex ? data->scenes[options.sceneIndex] :
                                                                       (data->scene ? *data->scene : data->scenes[0]);
    if(selected.name && *selected.name)
    {
        result.sceneName = selected.name;
    }
    else
    {
        const std::string_view fullPath(path);
        const size_t           slash    = fullPath.find_last_of("/\\");
        const std::string_view fileName = slash == std::string_view::npos ? fullPath : fullPath.substr(slash + 1);
        const size_t           dot      = fileName.find_last_of('.');
        result.sceneName = std::string(dot == std::string_view::npos ? fileName : fileName.substr(0, dot));
    }

    if(data->nodes_count > scene::InvalidIndex || data->meshes_count > scene::InvalidIndex
       || data->materials_count > scene::InvalidIndex || data->images_count > scene::InvalidIndex)
        return fail("resource count overflow");
    std::vector<uint32_t>                               remap(data->meshes_count, scene::InvalidIndex);
    std::vector<bool>                                   seen(data->nodes_count);
    std::vector<std::pair<const cgltf_node*, uint32_t>> stack;
    for(size_t i = selected.nodes_count; i > 0; --i)
        stack.emplace_back(selected.nodes[i - 1], scene::InvalidIndex);
    while(!stack.empty())
    {
        const auto [node, parent] = stack.back();
        stack.pop_back();
        const size_t index = node - data->nodes;
        ImportedNode desc;
        if(seen[index] || node->skin || node->weights_count || !ReadTransform(*node, desc.local))
        {
            SPARK_LOG_ERROR("glTF '{}': invalid or unsupported node {}", path, index);
            return false;
        }
        seen[index] = true;
        desc.parent = parent;
        if(node->name && *node->name)
            desc.name = node->name;

        if(node->mesh)
        {
            const auto&  mesh   = *node->mesh;
            const size_t id     = node->mesh - data->meshes;
            auto&        mapped = remap[id];
            if(mapped == scene::InvalidIndex)
            {
                if(!mesh.primitives_count || mesh.weights_count)
                    return fail("empty or morph mesh");
                if(mesh.primitives_count > scene::InvalidIndex - result.meshes.size())
                    return fail("primitive count overflow");
                mapped     = uint32_t(result.geometries.size());
                auto& dest = result.geometries.emplace_back();
                if(mesh.name)
                    dest.data.name = mesh.name;
                for(size_t i = 0; i < mesh.primitives_count; ++i)
                {
                    auto& binding  = dest.primitives.emplace_back();
                    binding.mesh   = {uint32_t(result.meshes.size())};
                    auto& range    = result.meshes.emplace_back();
                    range.geometry = {mapped};
                    range.name     = dest.data.name;
                    if(!AppendPrimitive(mesh.primitives[i], dest.data, range)
                       || !result.ReadMaterial(path, *data, mesh.primitives[i].material, binding.material))
                    {
                        SPARK_LOG_ERROR("glTF '{}': invalid node {}, mesh {}, primitive {}", path, index, id, i);
                        return false;
                    }
                }
            }
            desc.geometry = mapped;
        }
        const auto current = uint32_t(result.nodes.size());
        result.nodes.push_back(std::move(desc));
        for(size_t i = node->children_count; i > 0; --i)
            stack.emplace_back(node->children[i - 1], current);
    }
    // The deduplication keys borrow cgltf objects. Nothing in the payload needs the parser.
    result.images = {};
    result.mappedMaterials.clear();
    return true;
}

}  // namespace

flecs::entity ImportGLTF(scene::Scene& destination, const char* path, const GLTFImportOptions& options)
{
    ImportData data;
    if(!LoadGLTF(path, options, data))
        return {};
    if(!data.Validate(destination))
    {
        SPARK_LOG_ERROR("glTF '{}': invalid scene resources, hierarchy or storage capacity", path);
        return {};
    }
    return std::move(data).Publish(destination);
}

}  // namespace spark::asset
