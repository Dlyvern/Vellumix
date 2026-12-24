#ifndef VLX_ENGINE_ASSETS_TEXTURE_DATA_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_DATA_HPP

#include "vellumix/gpu/format.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlx::engine::assets
{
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

    bool loadTexture(const std::filesystem::path& path, TextureData& out);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_DATA_HPP
