#include "engine/assets/texture_import.hpp"

#include "engine/assets/asset_database.hpp"

#include "assets/imported_texture.hpp"
#include "assets/texture_compressor.hpp"
#include "assets/texture_decoder.hpp"

#include "vellumix/math/math.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>

namespace vlx::engine::assets
{
    TextureImporter::TextureImporter(const AssetDatabase& database) : m_cacheDirectory(database.getCacheDirectory()), m_assetsDirectory(database.getRoot())
    {

    }

    bool TextureImporter::load(const std::filesystem::path& texture, const TextureImport& settings, TextureData& out) const
    {
        constexpr bool k_saves = true;

        std::optional<ImportedTexture> imported = ImportedTexture::load(TextureCache(m_cacheDirectory, m_assetsDirectory), {texture, std::nullopt}, settings, k_saves);

        if(!imported)
            return false;

        out = std::move(imported->data);
        return true;
    }

    TextureKind TextureImporter::guessKind(const std::filesystem::path& texture)
    {
        constexpr uint32_t k_samples = 64;
        constexpr float k_lengthRoom = 0.2f;
        constexpr float k_largestTilt = 0.25f;
        constexpr float k_neededShare = 0.9f;

        TextureData data;

        if(!loadTexture(texture, data))
            return TextureKind::Color;

        if(data.format == gpu::Format::BC5Unorm)
            return TextureKind::Normal;

        const TextureData image = decodeLevel(std::move(data), 0);
        const auto* pixels = reinterpret_cast<const uint8_t*>(image.bytes.data());
        const uint32_t stepX = std::max(1u, image.width / k_samples);
        const uint32_t stepY = std::max(1u, image.height / k_samples);

        math::Vec2 tilt(0.0f);
        float directions = 0.0f;
        float count = 0.0f;

        for(uint32_t y = 0; y < image.height; y += stepY)
        {
            for(uint32_t x = 0; x < image.width; x += stepX)
            {
                const uint8_t* pixel = pixels + (size_t{y} * image.width + x) * sizeof(TextureCompressor::Pixel);
                const math::Vec3 direction = math::Vec3(pixel[0], pixel[1], pixel[2]) / 127.5f - 1.0f;

                tilt += math::Vec2(direction);
                directions += direction.z > 0.0f && std::abs(glm::length(direction) - 1.0f) < k_lengthRoom;
                ++count;
            }
        }

        const math::Vec2 average = glm::abs(tilt / count);
        const bool isNormal = directions >= count * k_neededShare && std::max(average.x, average.y) < k_largestTilt;
        return isNormal ? TextureKind::Normal : TextureKind::Color;
    }

    std::vector<MipLevel> TextureImporter::getMipmaps(const TextureImport& settings, uint32_t width, uint32_t height)
    {
        return TextureCompressor::getMipmaps(TextureCompressor::getFormat(settings), width, height);
    }
} //namespace vlx::engine::assets
