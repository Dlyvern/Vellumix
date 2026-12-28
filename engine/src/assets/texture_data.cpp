#include "engine/assets/texture_data.hpp"

#include "assets/dds_loader.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr std::array<std::string_view, 6> k_imageExtensions{".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd"};

        bool loadImage(const std::filesystem::path& path, TextureData& out)
        {
            const std::string utf8Path = core::toUtf8(path);

            int width = 0;
            int height = 0;
            int channels = 0;

            stbi_uc* pixels = stbi_load(utf8Path.c_str(), &width, &height, &channels, 4);

            if(!pixels)
            {
                VLX_ERROR("Failed to load image {}: {}", utf8Path, stbi_failure_reason());
                return false;
            }

            const uint64_t size = static_cast<uint64_t>(width) * static_cast<uint64_t>(height) * 4;

            out.format = gpu::Format::RGBA8Unorm;
            out.width = static_cast<uint32_t>(width);
            out.height = static_cast<uint32_t>(height);
            out.depth = 1;
            out.mipmaps = {MipLevel{out.width, out.height, 1, 0, size}};
            out.bytes.resize(size);
            std::memcpy(out.bytes.data(), pixels, size);

            stbi_image_free(pixels);
            return true;
        }
    } //namespace

    bool isImage(const std::filesystem::path& path)
    {
        return std::ranges::find(k_imageExtensions, core::toLower(core::toUtf8(path.extension()))) != k_imageExtensions.end();
    }

    bool loadTexture(const std::filesystem::path& path, TextureData& out)
    {
        const std::string ext = core::toLower(core::toUtf8(path.extension()));

        if(ext == ".dds")
        {
            return loadDds(path, out);
        }

        if(isImage(path))
        {
            return loadImage(path, out);
        }

        VLX_ERROR("Unsupported texture format '{}': {}", ext, core::toUtf8(path));
        return false;
    }

    bool loadSmallTexture(const std::filesystem::path& path, uint32_t largestSide, TextureData& out)
    {
        return core::toLower(core::toUtf8(path.extension())) == ".dds" && loadDds(path, out, largestSide);
    }

    uint64_t removeLargeLevels(TextureData& texture, uint32_t largestSide)
    {
        const auto firstSmall = std::ranges::find_if(texture.mipmaps, [largestSide](const MipLevel& level)
        {
            return std::max(level.width, level.height) <= largestSide;
        });

        uint64_t removedBytes = 0;

        for(auto level = texture.mipmaps.begin(); level != firstSmall; ++level)
            removedBytes += level->size;

        texture.mipmaps.erase(texture.mipmaps.begin(), firstSmall);

        for(MipLevel& level : texture.mipmaps)
            level.offset -= removedBytes;

        texture.width = texture.mipmaps.empty() ? 0 : texture.mipmaps.front().width;
        texture.height = texture.mipmaps.empty() ? 0 : texture.mipmaps.front().height;
        return removedBytes;
    }
} //namespace vlx::engine::assets
