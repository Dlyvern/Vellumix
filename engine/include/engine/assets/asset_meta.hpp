#ifndef VLX_ENGINE_ASSETS_ASSET_META_HPP
#define VLX_ENGINE_ASSETS_ASSET_META_HPP

#include "engine/assets/asset_id.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace vlx::engine::assets
{
    inline constexpr std::string_view k_metaExtension = ".vlxmeta";

    enum class DetailLevels
    {
        Automatic,
        Off
    };

    struct MeshSettings
    {
        DetailLevels detailLevels{DetailLevels::Automatic};
    };

    struct AssetMeta
    {
        AssetId id;
        std::unordered_map<std::string, MeshSettings> meshes;
    };

    std::filesystem::path getMetaPath(const std::filesystem::path& asset);
    std::string getImportSettings(const AssetMeta& meta);

    bool loadAssetMeta(const std::filesystem::path& path, AssetMeta& out);
    bool saveAssetMeta(const std::filesystem::path& path, const AssetMeta& meta);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_ASSET_META_HPP
