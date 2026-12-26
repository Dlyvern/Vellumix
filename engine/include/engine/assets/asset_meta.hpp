#ifndef VLX_ENGINE_ASSETS_ASSET_META_HPP
#define VLX_ENGINE_ASSETS_ASSET_META_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/detail_level.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace vlx::engine::assets
{
    inline constexpr std::string_view k_metaExtension = ".vlxmeta";

    enum class SpecularPacking
    {
        OcclusionRoughnessMetal,
        Ordinary
    };

    struct MeshSettings
    {
        DetailLevel detail{DetailLevel::Normal};
    };

    struct MaterialSettings
    {
        std::optional<AlphaMode> alphaMode;
        std::optional<bool> doubleSided;
        bool compressTextures{true};
    };

    struct ImportSettings
    {
        SpecularPacking specularPacking{SpecularPacking::OcclusionRoughnessMetal};
        std::unordered_map<std::string, MeshSettings> meshes;
        std::unordered_map<std::string, MaterialSettings> materials;

        MeshSettings getMesh(const std::string& name) const;
        MaterialSettings getMaterial(const std::string& name) const;
    };

    struct AssetMeta
    {
        AssetId id;
        ImportSettings importSettings;
    };

    std::filesystem::path getMetaPath(const std::filesystem::path& asset);

    bool loadAssetMeta(const std::filesystem::path& path, AssetMeta& out);
    bool saveAssetMeta(const std::filesystem::path& path, const AssetMeta& meta);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_ASSET_META_HPP
