#ifndef VLX_ENGINE_ASSETS_MATERIAL_FILE_HPP
#define VLX_ENGINE_ASSETS_MATERIAL_FILE_HPP

#include "engine/assets/asset_meta.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_data.hpp"

#include "vellumix/math/math.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace vlx::engine::assets
{
    inline constexpr std::string_view k_materialExtension = ".vlxmaterial";
    inline constexpr std::string_view k_materialFolder = "Materials";

    struct MaterialFile
    {
        AlphaMode surface{AlphaMode::Opaque};
        float alphaCutoff{0.5f};
        bool doubleSided{false};
        bool transparent{false};

        math::Vec4 color{1.0f};
        float roughness{0.5f};
        float metallic{0.0f};
        float occlusion{1.0f};
        math::Vec3 glow{0.0f};

        float subsurface{0.0f};
        math::Vec3 subsurfaceColor{1.0f};
        float flutter{0.0f};

        std::optional<AssetReference> baseColorTexture;
        std::optional<AssetReference> normalTexture;
        std::optional<AssetReference> occlusionRoughnessMetalTexture;
        std::optional<AssetReference> occlusionTexture;
        std::optional<AssetReference> roughnessTexture;
        std::optional<AssetReference> metallicTexture;
        std::optional<AssetReference> glowTexture;

        bool operator==(const MaterialFile&) const = default;
    };

    using MaterialPaths = std::unordered_map<std::string, std::filesystem::path>;
    using MaterialFiles = std::unordered_map<std::string, MaterialFile>;

    bool loadMaterial(const std::filesystem::path& path, MaterialFile& out);
    bool saveMaterial(const std::filesystem::path& path, const MaterialFile& material);

    MaterialFiles loadMaterials(const MaterialPaths& paths);

    std::string suggestMaterialName(const std::filesystem::path& folder);
    std::optional<std::filesystem::path> makeMaterialPath(const std::filesystem::path& folder, std::string_view name);

    std::string suggestMaterialFolder(const std::filesystem::path& model, const ImportSettings& settings);
    std::optional<std::filesystem::path> findMaterialFolder(const std::filesystem::path& root, const std::filesystem::path& modelFolder, std::string_view text);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MATERIAL_FILE_HPP
