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

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vlx::engine
{
    using MeshId = core::Handle<struct MeshTag>;
    using MaterialId = core::Handle<struct MaterialTag>;
    using TextureId = core::Handle<struct TextureTag>;

    struct Material
    {
        std::string name;
        assets::AssetId source;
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
            const assets::AssetId source = material.source;
            const MaterialId id = m_materials.add(std::move(material));

            if(source.isValid())
            {
                ++m_revision;
                ++m_sourceRevision;
                m_materialsBySource.emplace(source, id);
            }

            return id;
        }

        TextureId add(std::unique_ptr<gpu::Texture> texture, uint64_t look = 0)
        {
            return m_textures.add({std::move(texture), look});
        }

        void replace(MaterialId id, Material material)
        {
            ++m_revision;

            Material* existing = m_materials.get(id);

            if(!existing)
                return;

            if(existing->source != material.source)
            {
                ++m_sourceRevision;
                forgetSource(id);

                if(material.source.isValid())
                    m_materialsBySource.emplace(material.source, id);
            }

            *existing = std::move(material);
        }

        void setSettings(MeshId id, const assets::MeshSettings& settings)
        {
            ++m_revision;
            ++m_meshRevision;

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
            const StoredTexture* stored = m_textures.get(id);
            return stored ? stored->texture.get() : nullptr;
        }

        uint64_t getLook(TextureId id) const
        {
            const StoredTexture* stored = m_textures.get(id);
            return stored ? stored->look : 0;
        }

        MaterialId findMaterial(assets::AssetId source) const
        {
            const auto found = m_materialsBySource.find(source);
            return found != m_materialsBySource.end() ? found->second : MaterialId{};
        }

        void remove(MeshId id)
        {
            ++m_revision;
            m_meshes.remove(id);
        }

        void remove(MaterialId id)
        {
            ++m_revision;
            ++m_sourceRevision;
            forgetSource(id);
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
            ++m_sourceRevision;
            ++m_meshRevision;
            m_meshes.clear();
            m_materials.clear();
            m_materialsBySource.clear();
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
        uint64_t getSourceRevision() const { return m_sourceRevision; }
        uint64_t getMeshRevision() const { return m_meshRevision; }

    private:
        struct StoredTexture
        {
            std::unique_ptr<gpu::Texture> texture;
            uint64_t look{0};
        };

        void forgetSource(MaterialId id)
        {
            const Material* material = m_materials.get(id);

            if(!material || !material->source.isValid())
                return;

            const auto [first, last] = m_materialsBySource.equal_range(material->source);
            const auto found = std::find_if(first, last, [id](const auto& entry) { return entry.second == id; });

            if(found != last)
                m_materialsBySource.erase(found);
        }

        core::Pool<Mesh, MeshId> m_meshes;
        core::Pool<Material, MaterialId> m_materials;
        std::unordered_multimap<assets::AssetId, MaterialId> m_materialsBySource;
        core::Pool<StoredTexture, TextureId> m_textures;
        uint64_t m_revision{1};
        uint64_t m_sourceRevision{1};
        uint64_t m_meshRevision{1};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_ASSET_STORE_HPP
