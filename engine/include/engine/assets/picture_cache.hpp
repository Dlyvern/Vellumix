#ifndef VLX_ENGINE_ASSETS_PICTURE_CACHE_HPP
#define VLX_ENGINE_ASSETS_PICTURE_CACHE_HPP

#include "engine/assets/asset_meta.hpp"
#include "engine/assets/texture_picture.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace vlx::engine::assets
{
    class PictureCache
    {
    public:
        struct Source
        {
            std::filesystem::path file;
            TextureSettings settings;
        };

        PictureCache(const std::filesystem::path& cacheDirectory, const std::filesystem::path& assetsDirectory);

        std::optional<TexturePicture> load(const std::filesystem::path& asset, uint64_t content) const;
        bool save(const std::filesystem::path& asset, uint64_t content, const TexturePicture& picture) const;
        size_t removeOutdated() const;

        static uint64_t readContent(std::span<const Source> sources);

    private:
        std::filesystem::path getFile(const std::string& name) const;
        std::string getName(const std::filesystem::path& asset) const;

        std::filesystem::path m_directory;
        std::filesystem::path m_assets;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_PICTURE_CACHE_HPP
