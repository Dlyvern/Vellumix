#ifndef VLX_ENGINE_ASSETS_ASSET_META_HPP
#define VLX_ENGINE_ASSETS_ASSET_META_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/detail_level.hpp"

#include "vellumix/gpu/texture_tiling.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace vlx::engine::assets
{
    inline constexpr std::string_view k_metaExtension = ".vlxmeta";

    struct MeshSettings
    {
        DetailLevel detail{DetailLevel::Normal};
        float sway{0.0f};
    };

    struct MaterialSettings
    {
        std::optional<AssetReference> file;
        std::optional<AlphaMode> alphaMode;
        std::optional<bool> doubleSided;
        bool compressTextures{true};
        float subsurface{0.0f};
        math::Vec3 subsurfaceColor{1.0f};
        float flutter{0.0f};
    };

    struct ImportSettings
    {
        SpecularPacking specularPacking{SpecularPacking::OcclusionRoughnessMetal};
        std::unordered_map<std::string, MeshSettings> meshes;
        std::unordered_map<std::string, MaterialSettings> materials;

        MeshSettings getMesh(const std::string& name) const;
        MaterialSettings getMaterial(const std::string& name) const;
    };

    struct TextureSettings
    {
        std::optional<bool> compressed;
        bool flipGreen{false};
        uint32_t maximumSize{k_fullSize};
        gpu::TextureTiling tiling{gpu::TextureTiling::Repeat};
        bool alwaysFullSize{false};

        bool operator==(const TextureSettings&) const = default;
    };

    struct AssetMeta
    {
        AssetId id;
        ImportSettings importSettings;
        bool needsImport{false};
        TextureSettings textureSettings;
    };

    std::filesystem::path getMetaPath(const std::filesystem::path& asset);

    bool loadAssetMeta(const std::filesystem::path& path, AssetMeta& out);
    bool saveAssetMeta(const std::filesystem::path& path, const AssetMeta& meta);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_ASSET_META_HPP
