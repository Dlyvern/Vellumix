#ifndef VLX_ENGINE_ASSET_STORE_HPP
#define VLX_ENGINE_ASSET_STORE_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/detail_level.hpp"
#include "engine/geometry_buffer.hpp"

#include "vellumix/core/handle.hpp"
#include "vellumix/core/pool.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vlx::engine
{
    using MeshId = core::Handle<struct MeshTag>;
    using MaterialId = core::Handle<struct MaterialTag>;
    using TextureId = core::Handle<struct TextureTag>;

    struct Material
    {
        std::string name;
        TextureId baseColor;
        TextureId normal;
        TextureId orm;
        TextureId emissive;
        math::Vec4 baseColorFactor{1.0f};
        float metallic{0.0f};
        float roughness{0.5f};
        float occlusionStrength{1.0f};
        math::Vec3 emissiveColor{0.0f};
        float emissiveLuminance{500.0f};
        float subsurface{0.0f};
        math::Vec3 subsurfaceColor{1.0f};
        float flutter{0.0f};
        assets::AlphaMode alphaMode{assets::AlphaMode::Opaque};
        float alphaCutoff{0.5f};
        bool doubleSided{false};
        bool transparent{false};
    };

    struct SectionLevel
    {
        uint32_t firstIndex{0};
        uint32_t indexCount{0};
        float error{0.0f};
        assets::GroupRange groups;
    };

    struct MeshSection
    {
        uint32_t firstIndex{0};
        uint32_t indexCount{0};
        assets::GroupRange groups;
        MaterialId material;
        std::vector<SectionLevel> levels;
    };

    enum class Primitive
    {
        None,
        Cube,
        Sphere
    };

    struct Mesh
    {
        std::string name;
        assets::AssetId source;
        Primitive primitive{Primitive::None};
        std::shared_ptr<const GeometryBuffer> geometry;
        GeometryRange range;
        assets::VertexGrid grid;
        gpu::IndexType indexType{gpu::IndexType::Uint32};
        uint32_t firstVertex{0};
        std::vector<MeshSection> sections;
        math::AABB bounds;
        DetailLevel detail{DetailLevel::Normal};
        float sway{0.0f};
    };

    class AssetStore
    {
    public:
        AssetStore() = default;
        AssetStore(const AssetStore&) = delete;
        AssetStore& operator=(const AssetStore&) = delete;

        MeshId add(Mesh mesh)
        {
            return m_meshes.add(std::move(mesh));
        }

        MaterialId add(Material material)
        {
            return m_materials.add(std::move(material));
        }

        TextureId add(std::unique_ptr<gpu::Texture> texture)
        {
            return m_textures.add(std::move(texture));
        }

        void replace(MaterialId id, Material material)
        {
            ++m_revision;

            if(Material* existing = m_materials.get(id))
                *existing = std::move(material);
        }

        void setSettings(MeshId id, const assets::MeshSettings& settings)
        {
            ++m_revision;

            if(Mesh* mesh = m_meshes.get(id))
            {
                mesh->detail = settings.detail;
                mesh->sway = settings.sway;
            }
        }

        const Mesh* get(MeshId id) const { return m_meshes.get(id); }
        const Material* get(MaterialId id) const { return m_materials.get(id); }

        const gpu::Texture* get(TextureId id) const
        {
            const std::unique_ptr<gpu::Texture>* texture = m_textures.get(id);
            return texture ? texture->get() : nullptr;
        }

        void remove(MeshId id)
        {
            ++m_revision;
            m_meshes.remove(id);
        }

        void remove(MaterialId id)
        {
            ++m_revision;
            m_materials.remove(id);
        }

        void remove(TextureId id)
        {
            ++m_revision;
            m_textures.remove(id);
        }

        void clear()
        {
            ++m_revision;
            m_meshes.clear();
            m_materials.clear();
            m_textures.clear();
        }

        template<typename Fn>
        void eachMesh(Fn&& fn)
        {
            m_meshes.forEachWithHandle([&fn](MeshId id, const Mesh& mesh) { fn(id, mesh); });
        }

        uint32_t getMeshCount() const { return m_meshes.getCount(); }
        uint32_t getMaterialCount() const { return m_materials.getCount(); }
        uint32_t getTextureCount() const { return m_textures.getCount(); }
        uint64_t getRevision() const { return m_revision; }

    private:
        core::Pool<Mesh, MeshId> m_meshes;
        core::Pool<Material, MaterialId> m_materials;
        core::Pool<std::unique_ptr<gpu::Texture>, TextureId> m_textures;
        uint64_t m_revision{1};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_ASSET_STORE_HPP
