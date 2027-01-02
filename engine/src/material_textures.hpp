#ifndef VLX_ENGINE_MATERIAL_TEXTURES_HPP
#define VLX_ENGINE_MATERIAL_TEXTURES_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/shader_graph.hpp"
#include "engine/assets/texture_import.hpp"

#include "assets/texture_file.hpp"
#include "assets/texture_source.hpp"

#include "vellumix/gpu/texture_tiling.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    class MaterialTextures
    {
    public:
        static constexpr float k_missingColor = 0.2f;
        static constexpr float k_missingNumber = 0.5f;

        enum class Purpose
        {
            Scene,
            FarMeshes,
            Preview
        };

        struct BoxValue
        {
            math::Vec3 value{0.0f};
            std::optional<uint32_t> texture;
            assets::TextureContent content{assets::TextureContent::Color};
            float smallestRepeat{1.0f};
            bool cutsHoles{false};
        };

        struct UsedMaterial
        {
            assets::MaterialData data;
            assets::MaterialSettings settings;
            assets::AssetId source;
            uint32_t orm{assets::MaterialData::k_noTexture};
            float occlusion{1.0f};
            math::Vec2 repeat{1.0f};
            float opacity{assets::MaterialData::k_usualOpacity};
            math::Vec3 tint{1.0f};
            float refraction{assets::MaterialData::k_usualRefraction};
            float thickness{0.0f};
            assets::DecalChanges decalChanges;
            bool hasFile{false};
            std::string shader;
            std::vector<BoxValue> boxValues;
        };

        struct ReadyTexture
        {
            std::optional<assets::TextureFile> file;
            bool srgb{false};
            assets::TextureKind kind{assets::TextureKind::Data};
            gpu::TextureTiling tiling{gpu::TextureTiling::Repeat};
            bool alwaysFullSize{false};
            bool combined{false};
        };

        struct ReadyMaterials
        {
            std::vector<UsedMaterial> materials;
            std::vector<ReadyTexture> textures;
        };

        MaterialTextures(const assets::AssetDatabase& database, const assets::ModelData& source, const assets::ImportSettings& settings, const assets::MaterialFiles& files, Purpose purpose = Purpose::Scene);
        MaterialTextures(const assets::AssetDatabase& database, ReadyMaterials ready, Purpose purpose = Purpose::Scene);

        void setMaterials(const assets::ImportSettings& settings, const assets::MaterialFiles& files);

        const std::vector<UsedMaterial>& getMaterials() const;
        const std::vector<assets::TextureRef>& getTextures() const;
        size_t getTextureCount() const;
        assets::TextureSource getSource(size_t texture) const;
        bool isCombined(size_t texture) const;
        std::vector<std::optional<assets::TextureImport>> findImports() const;
        gpu::TextureTiling findTiling(size_t texture) const;
        bool isAlwaysFullSize(size_t texture) const;
        Purpose getPurpose() const;

    private:
        using Channels = std::array<uint32_t, 3>;
        using TextureSearch = std::function<uint32_t(const std::optional<assets::AssetReference>&, bool srgb)>;

        static void applyFile(const assets::MaterialFile& file, const TextureSearch& findTexture, UsedMaterial& material);
        static void removeNormalLook(const assets::ShaderGraph& shader, const assets::MaterialFile& file, UsedMaterial& material);
        void applyShader(const assets::ShaderGraph& shader, const TextureSearch& findTexture, UsedMaterial& material) const;
        assets::AssetId findSource(const std::optional<assets::AssetReference>& file) const;
        uint32_t findOrm(const assets::MaterialData& material, assets::SpecularPacking packing);
        uint32_t combine(const Channels& channels);

        const assets::AssetDatabase& m_database;
        const Purpose m_purpose{Purpose::Scene};
        const std::vector<assets::MaterialData> m_originalMaterials;
        const std::vector<ReadyTexture> m_ready;
        std::vector<assets::TextureRef> m_textures;
        std::unordered_map<size_t, Channels> m_combined;
        std::vector<UsedMaterial> m_materials;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MATERIAL_TEXTURES_HPP
