#ifndef VLX_ENGINE_ASSETS_TEXTURE_CACHE_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_CACHE_HPP

#include "assets/binary_file.hpp"
#include "assets/texture_file.hpp"
#include "assets/texture_compressor.hpp"
#include "assets/texture_source.hpp"

#include "engine/assets/texture_data.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace vlx::engine::assets
{
    struct TextureCacheKey
    {
        std::string path;
        FileStamp source;
        TextureImport settings;
        gpu::Format format{gpu::Format::Undefined};

        bool operator==(const TextureCacheKey&) const = default;
    };

    class TextureCache
    {
    public:
        TextureCache(const std::filesystem::path& cacheDirectory, const std::filesystem::path& assetsDirectory);

        std::optional<TextureCacheKey> makeKey(const TextureSource& source, const TextureImport& settings) const;

        bool load(const TextureCacheKey& key, TextureData& out) const;
        bool loadSmall(const TextureCacheKey& key, uint32_t largestSide, TextureData& out) const;
        bool save(const TextureCacheKey& key, const TextureData& texture) const;
        std::optional<TextureFile> find(const TextureCacheKey& key) const;
        size_t removeOutdated() const;

    private:
        std::optional<TextureCacheKey> makeFileKey(const std::filesystem::path& file, const TextureImport& settings) const;

        static void writeKey(BinaryWriter& writer, const TextureCacheKey& key);
        static TextureCacheKey readKey(BinaryReader& reader);
        static bool readHeader(BinaryReader& reader, const TextureCacheKey& key, TextureData& out);
        static uint8_t getSwitches(const TextureImport& settings);

        std::filesystem::path getFile(const TextureCacheKey& key) const;

        std::filesystem::path m_directory;
        std::filesystem::path m_assets;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_CACHE_HPP
