#include "assets/fbx_loader.hpp"

#include "engine/assets/model_data.hpp"

#include "assets/texture_finder.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include "ufbx.h"
#include "vellumix/math/math.hpp"

#include <array>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{
    inline constexpr std::uint32_t kInvalidIndex = 0xFFFF'FFFFu;

    struct SceneDeleter
    {
        void operator()(ufbx_scene* scene) const { ufbx_free_scene(scene); }
    };

    using ScenePtr = std::unique_ptr<ufbx_scene, SceneDeleter>;

    std::string toString(ufbx_string s)
    {
        return {s.data, s.length};
    }

    std::string formatError(const ufbx_error& error)
    {
        std::array<char, 1024> buffer{};
        const std::size_t length = ufbx_format_error(buffer.data(), buffer.size(), &error);
        std::string text(buffer.data(), length);
        while(!text.empty() && (text.back() == '\n' || text.back() == '\r'))
        {
            text.pop_back();
        }
        return text;
    }

    float toFloat(ufbx_real v) 
    {
        return static_cast<float>(v);
    }

    vlx::math::Vec3 toVec3(const ufbx_vec3& vec)
    {
        return vlx::math::Vec3{vec.x, vec.y, vec.z};
    }

    vlx::math::Vec2 toVec2(const ufbx_vec2& vec)
    {
        return vlx::math::Vec2{vec.x, vec.y};
    }

    vlx::math::Quat toQuat(const ufbx_quat& q)
    {
        return vlx::math::Quat(static_cast<float>(q.w), static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z));
    }

    std::string getOriginalPath(const ufbx_texture_file& file)
    {
        for(const ufbx_string path : {file.absolute_filename, file.relative_filename})
        {
            if(path.length > 0)
                return toString(path);
        }

        return toString(file.filename);
    }

    std::filesystem::path resolveTexturePath(const ufbx_texture_file& file, const std::string& originalPath, const vlx::engine::assets::TextureFinder& finder)
    {
        if(std::filesystem::path besideModel = finder.find(originalPath); !besideModel.empty())
            return besideModel;

        for(const ufbx_string text : {file.filename, file.absolute_filename})
        {
            const std::filesystem::path candidate = vlx::core::fromUtf8(toString(text));
            std::error_code ec;

            if(std::filesystem::is_regular_file(candidate, ec))
                return candidate;
        }

        return {};
    }

    static std::uint32_t textureIndex(const ufbx_material_map& map)
     {
        if (!map.texture || !map.texture_enabled)
            return kInvalidIndex;

        for (const ufbx_texture* texture : map.texture->file_textures)
        {
            if (texture->has_file) 
                return texture->file_index;
        }

        return kInvalidIndex;
    }

    bool isTransparent(const ufbx_material& material)
    {
        constexpr float k_minimum = 0.5f;

        if(textureIndex(material.pbr.emission_color) != kInvalidIndex)
            return false;

        const std::string name = vlx::core::toLower(toString(material.name));

        const size_t glass = name.find("glass");

        if(glass != std::string::npos && name.find("sign", glass) == std::string::npos)
            return true;

        if(material.shader_type == UFBX_SHADER_FBX_LAMBERT || material.shader_type == UFBX_SHADER_FBX_PHONG)
        {
            const vlx::math::Vec3 color = toVec3(material.fbx.transparency_color.value_vec3);
            return (color.x + color.y + color.z) / 3.0f * toFloat(material.fbx.transparency_factor.value_real) >= k_minimum;
        }

        return toFloat(material.pbr.transmission_factor.value_real) >= k_minimum;
    }
}

namespace vlx::engine::assets
{
    static_assert(sizeof(MeshVertex) == 32, "MeshVertex must have no padding for ufbx_generate_indices");

    bool loadFbx(const std::filesystem::path& path, ModelData& out, const std::function<bool(float)>& onProgress)
    {
        constexpr float k_fileShare = 0.6f;
        constexpr uint64_t k_progressBytes = 1024 * 1024;

        std::function<bool(float)> reportFile = [&onProgress](float fraction)
        {
            return !onProgress || onProgress(fraction * k_fileShare);
        };

        ufbx_load_opts opts{};
        opts.progress_interval_hint = k_progressBytes;
        opts.progress_cb.user = &reportFile;
        opts.progress_cb.fn = [](void* user, const ufbx_progress* progress)
        {
            const float fraction = progress->bytes_total > 0 ? static_cast<float>(progress->bytes_read) / static_cast<float>(progress->bytes_total) : 0.0f;
            return (*static_cast<std::function<bool(float)>*>(user))(fraction) ? UFBX_PROGRESS_CONTINUE : UFBX_PROGRESS_CANCEL;
        };
        opts.target_axes = ufbx_axes_right_handed_y_up;
        opts.target_unit_meters = 1.0f;
        opts.handedness_conversion_axis = UFBX_MIRROR_AXIS_X;
        opts.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
        opts.geometry_transform_handling = UFBX_GEOMETRY_TRANSFORM_HANDLING_MODIFY_GEOMETRY;
        opts.inherit_mode_handling = UFBX_INHERIT_MODE_HANDLING_COMPENSATE;
        opts.generate_missing_normals = true;
        opts.normalize_normals = true;
        opts.load_external_files = true; // .mtl files for OBJ
        opts.ignore_missing_external_files = true;

        const std::string utf8Path = core::toUtf8(path);

        ufbx_error error{};

        const ScenePtr scene(ufbx_load_file_len(utf8Path.data(), utf8Path.size(), &opts, &error));

        if(!scene)
        {
            if(error.type != UFBX_ERROR_CANCELLED)
                VLX_ERROR("Failed to load {} model: {}", utf8Path, formatError(error));

            return false;
        }

        for(const ufbx_warning& w : scene->metadata.warnings)
        {
            VLX_WARN("{}", std::string(w.description.data, w.description.length));
        }

        const TextureFinder finder(path);
        size_t missingTextures = 0;
        size_t embeddedTextures = 0;

        for(const auto& file : scene->texture_files)
        {
            // VLX_INFO("Texture: {}", std::string(file.filename.data, file.filename.length));
            TextureRef& texture = out.texturesData.emplace_back();
            texture.originalPath = getOriginalPath(file);
            texture.path = resolveTexturePath(file, texture.originalPath, finder);

            if (file.content.size > 0) 
            {
                const auto* bytes = static_cast<const std::byte*>(file.content.data);
                texture.embedded.assign(bytes, bytes + file.content.size);
            }

            if (texture.path.empty()) 
            {
                texture.path = core::fromUtf8(toString(file.filename));

                if (texture.embedded.empty())
                {
                    VLX_WARN("Texture not found: {}", toString(file.filename));
                    ++missingTextures;
                }
                else
                {
                    ++embeddedTextures;
                }
            }
        }

        for(const auto& src : scene->materials)
        {
            const ufbx_material_pbr_maps& pbr = src->pbr;

            const ufbx_exporter exporter = scene->metadata.exporter;
            const bool fromBlender = exporter == UFBX_EXPORTER_BLENDER_BINARY || exporter == UFBX_EXPORTER_BLENDER_ASCII;
            const ufbx_material_map& metalness = fromBlender ? src->fbx.reflection_factor : pbr.metalness;

            auto& materialData = out.materialsData.emplace_back();
            materialData.name = std::string(src->name.data, src->name.length);
            materialData.doubleSided = src->features.double_sided.enabled;
            materialData.transparent = isTransparent(*src);

            materialData.baseColorTexture = textureIndex(pbr.base_color);
            materialData.normalTexture = textureIndex(pbr.normal_map);
            materialData.metallicTexture = textureIndex(metalness);
            materialData.roughnessTexture = textureIndex(pbr.roughness);
            materialData.occlusionTexture = textureIndex(pbr.ambient_occlusion);
            materialData.specularTexture = textureIndex(pbr.specular_color);

            if(materialData.specularTexture == kInvalidIndex)
                materialData.specularTexture = textureIndex(src->fbx.specular_color);

            materialData.emissiveTexture = textureIndex(pbr.emission_color);
            materialData.opacityTexture = textureIndex(pbr.opacity);
            materialData.alphaMode = materialData.opacityTexture != kInvalidIndex ? AlphaMode::Mask : AlphaMode::Opaque;

            const auto scalar = [](const ufbx_material_map& map, std::uint32_t texture, float fallback)
            {
                if (texture != kInvalidIndex) 
                    return 1.0f;

                return map.has_value ? toFloat(map.value_real) : fallback;
            };

            const auto color = [](const ufbx_material_map& map, std::uint32_t texture, math::Vec3 fallback) 
            {
                if (texture != kInvalidIndex)
                    return math::Vec3(1.0f);

                return map.has_value ? toVec3(map.value_vec3) : fallback;
            };

            const float baseFactor = scalar(pbr.base_factor, kInvalidIndex, 1.0f);
            const float emissionFactor = scalar(pbr.emission_factor, kInvalidIndex, 1.0f);

            materialData.baseColor = math::Vec4(color(pbr.base_color, materialData.baseColorTexture, math::Vec3(1.0f)) * baseFactor, scalar(pbr.opacity, materialData.opacityTexture, 1.0f));

            materialData.emissive = color(pbr.emission_color, materialData.emissiveTexture, math::Vec3(0.0f)) * emissionFactor;

            materialData.metallic = scalar(metalness, materialData.metallicTexture, 0.0f);
            materialData.roughness = scalar(pbr.roughness, materialData.roughnessTexture, 0.5f);
        }

        for(const MaterialData& material : out.materialsData)
        {
            for(const uint32_t index : {material.baseColorTexture, material.emissiveTexture})
            {
                if(index < out.texturesData.size())
                {
                    out.texturesData[index].srgb = true;
                }
            }
        }

        std::vector<uint32_t> tri;

        for(size_t i = 0; i < scene->meshes.count; ++i)
        {
            const ufbx_mesh* mesh = scene->meshes.data[i];

            if(onProgress && !onProgress(k_fileShare + (1.0f - k_fileShare) * static_cast<float>(i) / static_cast<float>(scene->meshes.count)))
                return false;

            std::string meshName = toString(mesh->name);
            if(meshName.empty() && mesh->instances.count > 0)
            {
                meshName = toString(mesh->instances.data[0]->name);
            }

            if(mesh->num_triangles == 0 || mesh->instances.count == 0)
            {
                continue;
            }

            if(mesh->num_triangles > std::numeric_limits<uint32_t>::max() / 3)
            {
                VLX_WARN("Mesh {} is too big for 32-bit indices", meshName);
                continue;
            }

            if(mesh->blend_deformers.count > 0)
            {
                VLX_WARN("Mesh {}: blend shapes are ignored, importing base shape", meshName);
            }

            const uint32_t meshIndex = static_cast<uint32_t>(out.meshes.size());
            MeshData& meshData = out.meshes.emplace_back();
            meshData.name = meshName;
            meshData.vertices.reserve(mesh->num_triangles * 3);
            tri.resize(mesh->max_face_triangles * 3);

            for(const ufbx_mesh_part& part : mesh->material_parts)
            {
                if(part.num_triangles == 0)
                {
                    continue;
                }

                MeshPart& meshPart = meshData.parts.emplace_back();
                meshPart.indexOffset = static_cast<uint32_t>(meshData.vertices.size());

                if(part.index < mesh->materials.count && mesh->materials.data[part.index])
                {
                    meshPart.materialIndex = mesh->materials.data[part.index]->typed_id;
                }

                for(const uint32_t faceIndex : part.face_indices)
                {
                    const ufbx_face face = mesh->faces.data[faceIndex];
                    const uint32_t triCount = ufbx_triangulate_face(tri.data(), tri.size(), mesh, face);

                    for(uint32_t k = 0; k < triCount * 3; ++k)
                    {
                        const uint32_t corner = tri[k];

                        MeshVertex& vertex = meshData.vertices.emplace_back();
                        vertex.position = toVec3(ufbx_get_vertex_vec3(&mesh->vertex_position, corner));
                        vertex.normal = toVec3(ufbx_get_vertex_vec3(&mesh->vertex_normal, corner));
                        vertex.uv = math::Vec2(0.0f);

                        if(mesh->vertex_uv.exists)
                        {
                            const math::Vec2 uv = toVec2(ufbx_get_vertex_vec2(&mesh->vertex_uv, corner));
                            vertex.uv = math::Vec2(uv.x, 1.0f - uv.y);
                        }
                    }
                }

                meshPart.indexCount = static_cast<uint32_t>(meshData.vertices.size()) - meshPart.indexOffset;
            }

            ufbx_vertex_stream stream{meshData.vertices.data(), meshData.vertices.size(), sizeof(MeshVertex)};
            meshData.indices.resize(meshData.vertices.size());
            const size_t unique = ufbx_generate_indices(&stream, 1, meshData.indices.data(), meshData.indices.size(), nullptr, &error);

            if(error.type != UFBX_ERROR_NONE)
            {
                VLX_ERROR("Mesh {}: {}", meshName, formatError(error));
                return false;
            }

            meshData.vertices.resize(unique);

            for(const ufbx_node* node : mesh->instances)
            {
                MeshInstance& instance = out.instances.emplace_back();
                instance.name = toString(node->name);
                instance.meshIndex = meshIndex;
                const ufbx_transform transform = ufbx_matrix_to_transform(&node->geometry_to_world);
                instance.position = toVec3(transform.translation);
                instance.rotation = toQuat(transform.rotation);
                instance.scale = toVec3(transform.scale);
            }
        }

        size_t partCount = 0;
        for(const MeshData& meshData : out.meshes)
        {
            partCount += meshData.parts.size();
        }

        VLX_INFO("{} textures ({} missing, {} only inside the model file), {} materials, {} parts", out.texturesData.size(), missingTextures, embeddedTextures, out.materialsData.size(), partCount);

        return true;
    }

} //namespace vlx::engine::assets
