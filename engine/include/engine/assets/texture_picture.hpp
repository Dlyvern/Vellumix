#ifndef VLX_ENGINE_ASSETS_TEXTURE_PICTURE_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_PICTURE_HPP

#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlx::engine::assets
{
    struct TexturePicture
    {
        uint32_t width{0};
        uint32_t height{0};
        uint32_t sourceWidth{0};
        uint32_t sourceHeight{0};
        std::vector<uint8_t> pixels;
    };

    bool loadTexturePicture(const std::filesystem::path& path, uint32_t side, TexturePicture& out);
    TexturePicture shrinkPicture(const TexturePicture& picture, uint32_t side);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_PICTURE_HPP
