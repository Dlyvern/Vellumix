#ifndef VLX_ENGINE_ASSETS_TEXTURE_DATA_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_DATA_HPP

#include "vellumix/gpu/format.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <vector>

namespace vlx::engine::assets
{
    inline constexpr uint32_t k_fullSize = std::numeric_limits<uint32_t>::max();

    struct MipLevel
    {
        uint32_t width{0};
        uint32_t height{0};
        uint32_t depth{1};
        uint64_t offset{0};
        uint64_t size{0};
    };

    struct TextureData
    {
        gpu::Format format{gpu::Format::Undefined};
        uint32_t width{0};
        uint32_t height{0};
        uint32_t depth{1};
        std::vector<MipLevel> mipmaps;
        std::vector<std::byte> bytes;
    };

    bool isImage(const std::filesystem::path& path);
    bool isSupportedTexture(const std::filesystem::path& path);

    bool loadTexture(const std::filesystem::path& path, TextureData& out);
    bool loadSmallTexture(const std::filesystem::path& path, uint32_t largestSide, TextureData& out);
    bool loadTextureLayout(const std::filesystem::path& path, TextureData& out);

    uint64_t removeLargeLevels(TextureData& texture, uint32_t largestSide);
    uint64_t makeLookChecksum(const TextureData& texture);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_DATA_HPP
