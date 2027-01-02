#ifndef VLX_ENGINE_ASSETS_MATERIAL_FILE_HPP
#define VLX_ENGINE_ASSETS_MATERIAL_FILE_HPP

#include "engine/assets/asset_meta.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/assets/material_parent.hpp"
#include "engine/assets/material_path.hpp"
#include "engine/assets/shader_graph.hpp"

#include "vellumix/math/math.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vlx::engine::assets
{
    inline constexpr std::string_view k_materialExtension = ".vlxmaterial";
    inline constexpr std::string_view k_materialFolder = "Materials";
    inline constexpr float k_smallestRepeat = 0.01f;
    inline constexpr float k_largestRepeat = 1000.0f;
    inline constexpr float k_weakestRefraction = 1.0f;
    inline constexpr float k_strongestRefraction = 3.0f;
    inline constexpr float k_largestThickness = 1000.0f;

    struct MaterialFile
    {
        AlphaMode surface{AlphaMode::Opaque};
        float alphaCutoff{0.5f};
        bool doubleSided{false};
        float opacity{MaterialData::k_usualOpacity};
        math::Vec3 tint{1.0f};
        float refraction{MaterialData::k_usualRefraction};
        float thickness{0.0f};
        DecalChanges decalChanges;

        math::Vec4 color{1.0f};
        float roughness{0.5f};
        float metallic{0.0f};
        float occlusion{1.0f};
        math::Vec3 glow{0.0f};

        float subsurface{0.0f};
        math::Vec3 subsurfaceColor{1.0f};
        float flutter{0.0f};

        math::Vec2 repeat{1.0f};
        std::optional<AssetReference> baseColorTexture;
        std::optional<AssetReference> normalTexture;
        std::optional<AssetReference> occlusionRoughnessMetalTexture;
        std::optional<AssetReference> occlusionTexture;
        std::optional<AssetReference> roughnessTexture;
        std::optional<AssetReference> metallicTexture;
        std::optional<AssetReference> glowTexture;

        std::optional<ShaderGraph> shader;
        std::optional<MaterialParent> parent;

        void setSurface(AlphaMode newSurface);
        std::vector<AssetReference> getTextures() const;

        bool operator==(const MaterialFile&) const = default;
    };

    using MaterialFiles = std::unordered_map<std::string, MaterialFile>;

    bool loadMaterial(const MaterialPath& path, MaterialFile& out);
    bool saveMaterial(const std::filesystem::path& path, const MaterialFile& material);

    MaterialFiles loadMaterials(const MaterialPaths& paths);

    MaterialFile makeChildMaterial(const MaterialFile& parent, MaterialParent link);
    std::optional<AssetReference> findParentMaterial(const std::filesystem::path& material);

    std::string suggestMaterialName(const std::filesystem::path& folder, std::string_view wanted = "New Material");
    std::optional<std::filesystem::path> makeMaterialPath(const std::filesystem::path& folder, std::string_view name);

    std::string suggestMaterialFolder(const std::filesystem::path& model, const ImportSettings& settings);
    std::optional<std::filesystem::path> findMaterialFolder(const std::filesystem::path& root, const std::filesystem::path& modelFolder, std::string_view text);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MATERIAL_FILE_HPP
