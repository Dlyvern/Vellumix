#include "assets/imported_texture.hpp"

#include "assets/texture_compressor.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace vlx::engine::assets
{
    static void limitSize(TextureData& texture, uint32_t maximumSize)
    {
        const MipLevel& smallest = texture.mipmaps.back();
        const uint64_t removedBytes = removeLargeLevels(texture, std::max({maximumSize, smallest.width, smallest.height}));

        texture.bytes.erase(texture.bytes.begin(), texture.bytes.begin() + static_cast<std::ptrdiff_t>(removedBytes));
    }

    std::optional<ImportedTexture> ImportedTexture::load(const TextureCache& cache, const TextureSource& source, const TextureImport& settings, bool saves)
    {
        if(source.ready)
        {
            std::optional<TextureData> texture = source.ready->load(source.ready->findLevel(settings.maximumSize));
            return texture ? std::optional(ImportedTexture{std::move(*texture), true}) : std::nullopt;
        }

        const std::optional<TextureCacheKey> key = cache.makeKey(source, settings);
        const bool isLimited = settings.maximumSize != k_fullSize;
        ImportedTexture imported;

        if(key && (isLimited ? cache.loadSmall(*key, settings.maximumSize, imported.data) : cache.load(*key, imported.data)))
        {
            imported.cached = true;
            return imported;
        }

        const bool isSmall = isLimited && !source.channels && loadSmallTexture(source.path, settings.maximumSize, imported.data);

        if(isSmall && !imported.data.mipmaps.empty())
            return imported;

        if(!source.load(imported.data))
            return std::nullopt;

        if(imported.data.format == gpu::Format::RGBA8Unorm)
        {
            imported.data = TextureCompressor(settings).convert(imported.data);

            if(key && saves)
                cache.save(*key, imported.data);
        }

        if(isLimited)
            limitSize(imported.data, settings.maximumSize);

        return imported;
    }
} //namespace vlx::engine::assets
