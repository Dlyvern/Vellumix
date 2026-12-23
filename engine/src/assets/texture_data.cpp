#include "engine/assets/texture_data.hpp"

#include "assets/dds_loader.hpp"

#include "vellumix/core/log.hpp"

#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cctype>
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
            const std::u8string u8 = path.u8string();
            const std::string utf8Path{u8.begin(), u8.end()};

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

    bool loadTexture(const std::filesystem::path& path, TextureData& out)
    {
        std::string ext = path.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c)
        {
            return static_cast<char>(std::tolower(c));
        });

        if(ext == ".dds")
        {
            return loadDds(path, out);
        }

        if(std::find(k_imageExtensions.begin(), k_imageExtensions.end(), ext) != k_imageExtensions.end())
        {
            return loadImage(path, out);
        }

        VLX_ERROR("Unsupported texture format '{}': {}", ext, path.string());
        return false;
    }
} //namespace vlx::engine::assets
