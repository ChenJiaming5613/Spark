#include "asset.h"

#include "utils/file.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>

#include <glm/gtc/quaternion.hpp>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace spark::asset {
namespace {

constexpr std::string_view kBase64Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

template <typename T>
using IndexMap = std::unordered_map<const T*, uint32_t>;

template <typename T>
uint32_t FindIndex(const IndexMap<T>& indices, const T* item)
{
    if(item == nullptr)
        return kInvalidIndex;
    const auto found = indices.find(item);
    return found == indices.end() ? kInvalidIndex : found->second;
}

bool ToFilter(cgltf_filter_type value, Sampler::Filter& out)
{
    switch(value)
    {
        case cgltf_filter_type_undefined:
            return true;  // keep the glTF default
        case cgltf_filter_type_nearest:
            out = Sampler::Filter::Nearest;
            return true;
        case cgltf_filter_type_linear:
            out = Sampler::Filter::Linear;
            return true;
        case cgltf_filter_type_nearest_mipmap_nearest:
            out = Sampler::Filter::NearestMipmapNearest;
            return true;
        case cgltf_filter_type_linear_mipmap_nearest:
            out = Sampler::Filter::LinearMipmapNearest;
            return true;
        case cgltf_filter_type_nearest_mipmap_linear:
            out = Sampler::Filter::NearestMipmapLinear;
            return true;
        case cgltf_filter_type_linear_mipmap_linear:
            out = Sampler::Filter::LinearMipmapLinear;
            return true;
        default:
            return false;
    }
}

bool ToWrap(cgltf_wrap_mode value, Sampler::Wrap& out)
{
    switch(value)
    {
        case cgltf_wrap_mode_clamp_to_edge:
            out = Sampler::Wrap::ClampToEdge;
            return true;
        case cgltf_wrap_mode_mirrored_repeat:
            out = Sampler::Wrap::MirroredRepeat;
            return true;
        case cgltf_wrap_mode_repeat:
            out = Sampler::Wrap::Repeat;
            return true;
        default:
            return false;
    }
}

bool ToAlphaMode(cgltf_alpha_mode value, AlphaMode& out)
{
    switch(value)
    {
        case cgltf_alpha_mode_opaque:
            out = AlphaMode::Opaque;
            return true;
        case cgltf_alpha_mode_mask:
            out = AlphaMode::Mask;
            return true;
        case cgltf_alpha_mode_blend:
            out = AlphaMode::Blend;
            return true;
        default:
            return false;
    }
}

bool DecomposeTransform(const cgltf_float* matrix, Node& out)
{
    glm::mat4 transform;
    for(size_t column = 0; column < 4; ++column)
        for(size_t row = 0; row < 4; ++row)
            transform[column][row] = matrix[column * 4 + row];

    const glm::vec3 columns[3] = {glm::vec3(transform[0]), glm::vec3(transform[1]), glm::vec3(transform[2])};
    glm::vec3       scale{glm::length(columns[0]), glm::length(columns[1]), glm::length(columns[2])};
    if(scale.x <= 0.0F || scale.y <= 0.0F || scale.z <= 0.0F)
        return false;

    glm::mat3 rotation{columns[0] / scale.x, columns[1] / scale.y, columns[2] / scale.z};
    if(glm::determinant(rotation) < 0.0F)
    {
        scale.x     = -scale.x;
        rotation[0] = -rotation[0];
    }

    out.translation = glm::vec3(transform[3]);
    out.rotation    = glm::quat_cast(rotation);
    out.scale       = scale;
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

bool DecodeImage(std::span<const uint8_t> bytes, Image& out)
{
    if(bytes.empty() || bytes.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
        return false;

    const auto size     = static_cast<int>(bytes.size());
    int        width    = 0;
    int        height   = 0;
    int        channels = 0;
    if(!stbi_info_from_memory(bytes.data(), size, &width, &height, &channels) || width <= 0 || height <= 0)
        return false;
    if(static_cast<size_t>(width) > std::vector<uint8_t>{}.max_size() / STBI_rgb_alpha)
        return false;
    const size_t rowBytes = static_cast<size_t>(width) * STBI_rgb_alpha;
    if(static_cast<size_t>(height) > std::vector<uint8_t>{}.max_size() / rowBytes)
        return false;
    const size_t byteCount = rowBytes * static_cast<size_t>(height);

    int                                                  decodedWidth  = 0;
    int                                                  decodedHeight = 0;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes.data(), size, &decodedWidth, &decodedHeight, &channels, STBI_rgb_alpha), stbi_image_free);
    if(!pixels || decodedWidth != width || decodedHeight != height)
        return false;

    out.width  = static_cast<uint32_t>(width);
    out.height = static_cast<uint32_t>(height);
    out.pixels.assign(pixels.get(), pixels.get() + byteCount);
    return true;
}

bool ReadTextureBytes(const char* modelPath, const cgltf_image& image, std::vector<uint8_t>& out)
{
    if(image.uri)
    {
        const auto uri = DecodeUri(image.uri);
        if(!uri)
            return false;
        if(uri->starts_with("data:"))
        {
            auto bytes = DataUriBytes(*uri, "image/png");
            if(!bytes)
                bytes = DataUriBytes(*uri, "image/jpeg");
            if(!bytes)
                return false;
            out = std::move(*bytes);
            return true;
        }
        const auto resolved = ResolveUri(modelPath, *uri);
        return resolved && utils::ReadFile(resolved->c_str(), out);
    }
    if(!image.buffer_view || !image.buffer_view->buffer || !image.buffer_view->buffer->data)
        return false;
    const auto& view = *image.buffer_view;
    if(view.offset > view.buffer->size || view.size > view.buffer->size - view.offset)
        return false;
    const auto* base = static_cast<const uint8_t*>(view.buffer->data) + view.offset;
    out.assign(base, base + view.size);
    return true;
}

std::optional<std::span<const uint8_t>> ViewBytes(const cgltf_buffer_view& view)
{
    if(!view.buffer || !view.buffer->data || view.offset > view.buffer->size || view.size > view.buffer->size - view.offset)
        return std::nullopt;
    return std::span<const uint8_t>{static_cast<const uint8_t*>(view.buffer->data) + view.offset, view.size};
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
        if(primitive.attributes[i].type == type)
            return &primitive.attributes[i];
    return nullptr;
}

bool BuildTextureInfo(const cgltf_texture_view& view, const IndexMap<cgltf_texture>& textureIndices, TextureInfo& out)
{
    out = TextureInfo{};
    if(view.texture)
    {
        const auto index = FindIndex(textureIndices, view.texture);
        if(index == kInvalidIndex || view.texcoord < 0 || view.texcoord > UINT8_MAX)
            return false;
        out.texture  = index;
        out.texCoord = static_cast<uint8_t>(view.texcoord);
    }
    return true;
}

bool BuildMaterial(const cgltf_material& source, const IndexMap<cgltf_texture>& textureIndices, Material& out)
{
    out = Material{};
    if(source.name)
        out.name = source.name;

    const auto& pbr = source.pbr_metallic_roughness;
    for(size_t i = 0; i < 4; ++i)
        out.pbrMetallicRoughness.baseColorFactor[i] = pbr.base_color_factor[i];
    out.pbrMetallicRoughness.metallicFactor  = pbr.metallic_factor;
    out.pbrMetallicRoughness.roughnessFactor = pbr.roughness_factor;
    if(!BuildTextureInfo(pbr.base_color_texture, textureIndices, out.pbrMetallicRoughness.baseColorTexture)
       || !BuildTextureInfo(pbr.metallic_roughness_texture, textureIndices, out.pbrMetallicRoughness.metallicRoughnessTexture)
       || !BuildTextureInfo(source.normal_texture, textureIndices, out.normalTexture)
       || !BuildTextureInfo(source.occlusion_texture, textureIndices, out.occlusionTexture)
       || !BuildTextureInfo(source.emissive_texture, textureIndices, out.emissiveTexture))
        return false;
    out.normalTexture.scale       = source.normal_texture.scale;
    out.occlusionTexture.strength = source.occlusion_texture.scale;

    for(size_t i = 0; i < 3; ++i)
        out.emissiveFactor[i] = source.emissive_factor[i];
    if(!ToAlphaMode(source.alpha_mode, out.alphaMode))
        return false;
    out.alphaCutoff = source.alpha_cutoff;
    out.doubleSided = source.double_sided != 0;
    return true;
}

bool BuildMesh(const cgltf_mesh& source, const IndexMap<cgltf_material>& materialIndices, Mesh& mesh)
{
    if(source.name)
        mesh.name = source.name;
    for(size_t i = 0; i < source.primitives_count; ++i)
    {
        const auto& primitive = source.primitives[i];
        if(primitive.type != cgltf_primitive_type_triangles)
            return false;

        const auto* position = FindAttribute(primitive, cgltf_attribute_type_position);
        if(!position || !position->data || position->data->count == 0 || position->data->count >= kInvalidIndex)
            return false;
        const auto* normal = FindAttribute(primitive, cgltf_attribute_type_normal);
        const auto* uv     = FindAttribute(primitive, cgltf_attribute_type_texcoord);
        const auto  count  = static_cast<uint32_t>(position->data->count);
        const auto  base   = static_cast<uint32_t>(mesh.vertices.size());

        for(uint32_t v = 0; v < count; ++v)
        {
            Vertex vertex;
            float  values[3]{};
            if(!cgltf_accessor_read_float(position->data, v, values, 3))
                return false;
            vertex.position = glm::vec3(values[0], values[1], values[2]);
            if(normal)
            {
                if(!cgltf_accessor_read_float(normal->data, v, values, 3))
                    return false;
                vertex.normal = glm::vec3(values[0], values[1], values[2]);
            }
            if(uv)
            {
                if(!cgltf_accessor_read_float(uv->data, v, values, 2))
                    return false;
                vertex.uv = glm::vec2(values[0], values[1]);
            }
            mesh.vertices.push_back(vertex);
        }

        Primitive part;
        part.firstIndex = static_cast<uint32_t>(mesh.indices.size());
        if(primitive.material)
        {
            part.material = FindIndex(materialIndices, primitive.material);
            if(part.material == kInvalidIndex)
                return false;
        }

        if(primitive.indices)
        {
            if(primitive.indices->count == 0 || primitive.indices->count % 3 != 0)
                return false;
            for(size_t j = 0; j < primitive.indices->count; ++j)
            {
                const auto index = cgltf_accessor_read_index(primitive.indices, j);
                if(index >= count)
                    return false;
                mesh.indices.push_back(base + static_cast<uint32_t>(index));
            }
        }
        else
        {
            if(count % 3 != 0)
                return false;
            for(uint32_t v = 0; v < count; ++v)
                mesh.indices.push_back(base + v);
        }
        part.indexCount = static_cast<uint32_t>(mesh.indices.size()) - part.firstIndex;
        if(part.indexCount == 0)
            return false;
        mesh.primitives.push_back(part);
    }
    return !mesh.vertices.empty() && !mesh.indices.empty();
}

bool BuildImages(const char* path, const cgltf_data& data, Model& model, IndexMap<cgltf_image>& imageIndices)
{
    for(size_t i = 0; i < data.images_count; ++i)
    {
        const auto&          image = data.images[i];
        std::vector<uint8_t> bytes;
        if(!ReadTextureBytes(path, image, bytes))
            return false;
        Image decoded;
        if(!DecodeImage(bytes, decoded))
            return false;
        imageIndices.emplace(&image, static_cast<uint32_t>(model.images.size()));
        model.images.push_back(std::move(decoded));
    }
    return true;
}

bool BuildSamplers(const cgltf_data& data, Model& model)
{
    for(size_t i = 0; i < data.samplers_count; ++i)
    {
        Sampler     sampler;
        const auto& source = data.samplers[i];
        if(!ToFilter(source.mag_filter, sampler.magFilter) || !ToFilter(source.min_filter, sampler.minFilter)
           || !ToWrap(source.wrap_s, sampler.wrapS) || !ToWrap(source.wrap_t, sampler.wrapT))
            return false;
        model.samplers.push_back(sampler);
    }
    return true;
}

bool BuildTextures(const cgltf_data& data, const IndexMap<cgltf_image>& imageIndices, const IndexMap<cgltf_sampler>& samplerIndices, Model& model)
{
    for(size_t i = 0; i < data.textures_count; ++i)
    {
        const auto& source = data.textures[i];
        if(!source.image)
            return false;
        Texture texture;
        texture.image = FindIndex(imageIndices, source.image);
        if(texture.image == kInvalidIndex)
            return false;
        texture.sampler = FindIndex(samplerIndices, source.sampler);
        model.textures.push_back(texture);
    }
    return true;
}

bool BuildNodes(const cgltf_data& data, const IndexMap<cgltf_mesh>& meshIndices, Model& model, IndexMap<cgltf_node>& nodeIndices)
{
    nodeIndices.reserve(data.nodes_count);
    for(size_t i = 0; i < data.nodes_count; ++i)
        nodeIndices.emplace(&data.nodes[i], static_cast<uint32_t>(i));

    for(size_t i = 0; i < data.nodes_count; ++i)
    {
        const auto& source = data.nodes[i];
        Node        node;
        if(source.name)
            node.name = source.name;
        node.mesh = FindIndex(meshIndices, source.mesh);
        if(source.mesh && node.mesh == kInvalidIndex)
            return false;

        if(source.has_matrix)
        {
            if(!DecomposeTransform(source.matrix, node))
                return false;
        }
        else
        {
            for(size_t c = 0; c < 3; ++c)
            {
                node.translation[c] = source.translation[c];
                node.scale[c]       = source.scale[c];
            }
            node.rotation = glm::quat{source.rotation[3], source.rotation[0], source.rotation[1], source.rotation[2]};
        }

        for(size_t c = 0; c < source.children_count; ++c)
        {
            const auto index = FindIndex(nodeIndices, source.children[c]);
            if(index == kInvalidIndex)
                return false;
            node.children.push_back(index);
        }
        model.nodes.push_back(std::move(node));
    }
    return true;
}

bool BuildScenes(const cgltf_data& data, const IndexMap<cgltf_node>& nodeIndices, Model& model)
{
    for(size_t i = 0; i < data.scenes_count; ++i)
    {
        const auto& source = data.scenes[i];
        Scene       scene;
        if(source.name)
            scene.name = source.name;
        for(size_t n = 0; n < source.nodes_count; ++n)
        {
            const auto index = FindIndex(nodeIndices, source.nodes[n]);
            if(index == kInvalidIndex)
                return false;
            scene.roots.push_back(index);
        }
        model.scenes.push_back(std::move(scene));
    }

    if(data.scene)
    {
        const auto index = static_cast<size_t>(data.scene - data.scenes);
        if(index >= data.scenes_count)
            return false;
        model.defaultScene = static_cast<uint32_t>(index);
    }
    return true;
}

void Fail(std::string* error, const char* message)
{
    if(error)
        *error = message;
}

}  // namespace

bool LoadImage(const char* path, Image& out, std::string* error)
{
    if(!path || !*path)
    {
        Fail(error, "empty image path");
        return false;
    }
    std::vector<uint8_t> bytes;
    if(!utils::ReadFile(path, bytes))
    {
        Fail(error, "image file read failed");
        return false;
    }
    Image decoded;
    if(!DecodeImage(bytes, decoded))
    {
        Fail(error, "invalid or unsupported PNG/JPEG image");
        return false;
    }
    out = std::move(decoded);
    return true;
}

bool LoadModel(const char* path, Model& out, std::string* error)
{
    if(!path || !*path)
    {
        Fail(error, "empty model path");
        return false;
    }

    std::vector<uint8_t> file;
    if(!utils::ReadFile(path, file) || file.empty() || file.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
    {
        Fail(error, "model file read failed");
        return false;
    }

    const cgltf_options options{};
    cgltf_data*         parsed = nullptr;
    if(cgltf_parse(&options, file.data(), file.size(), &parsed) != cgltf_result_success)
    {
        Fail(error, "glTF parse failed");
        return false;
    }
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(parsed, cgltf_free);

    if(std::strcmp(data->asset.version, "2.0") != 0 || data->extensions_required_count != 0)
    {
        Fail(error, "unsupported glTF version or required extension");
        return false;
    }

    std::vector<std::vector<uint8_t>> buffers;
    if(!ReadBuffers(path, *data, buffers))
    {
        Fail(error, "glTF buffer read failed");
        return false;
    }

    Model                    result;
    IndexMap<cgltf_image>    imageIndices;
    IndexMap<cgltf_sampler>  samplerIndices;
    IndexMap<cgltf_texture>  textureIndices;
    IndexMap<cgltf_material> materialIndices;
    IndexMap<cgltf_mesh>     meshIndices;
    IndexMap<cgltf_node>     nodeIndices;

    if(!BuildImages(path, *data, result, imageIndices) || !BuildSamplers(*data, result))
    {
        Fail(error, "glTF image decode failed");
        return false;
    }
    for(size_t i = 0; i < data->samplers_count; ++i)
        samplerIndices.emplace(&data->samplers[i], static_cast<uint32_t>(i));

    if(!BuildTextures(*data, imageIndices, samplerIndices, result))
    {
        Fail(error, "glTF texture references an invalid image or sampler");
        return false;
    }
    for(size_t i = 0; i < data->textures_count; ++i)
        textureIndices.emplace(&data->textures[i], static_cast<uint32_t>(i));

    for(size_t i = 0; i < data->materials_count; ++i)
    {
        Material material;
        if(!BuildMaterial(data->materials[i], textureIndices, material))
        {
            Fail(error, "glTF material references an invalid texture");
            return false;
        }
        materialIndices.emplace(&data->materials[i], static_cast<uint32_t>(i));
        result.materials.push_back(std::move(material));
    }

    for(size_t i = 0; i < data->meshes_count; ++i)
    {
        Mesh mesh;
        if(!BuildMesh(data->meshes[i], materialIndices, mesh))
        {
            Fail(error, "unsupported or malformed glTF geometry");
            return false;
        }
        meshIndices.emplace(&data->meshes[i], static_cast<uint32_t>(i));
        result.meshes.push_back(std::move(mesh));
    }

    if(!BuildNodes(*data, meshIndices, result, nodeIndices) || !BuildScenes(*data, nodeIndices, result))
    {
        Fail(error, "glTF hierarchy references an invalid node or mesh");
        return false;
    }

    out = std::move(result);
    return true;
}

}  // namespace spark::asset
