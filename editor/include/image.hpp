#ifndef VLX_EDITOR_IMAGE_HPP
#define VLX_EDITOR_IMAGE_HPP

#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlx::editor
{
    struct Image
    {
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> rgb;
    };

    struct ImageArea
    {
        uint32_t left{0};
        uint32_t top{0};
        uint32_t width{0};
        uint32_t height{0};
    };

    Image shrinkToWidth(const Image& image, uint32_t maxWidth);
    Image cutOut(const Image& image, const ImageArea& area);

    std::vector<uint8_t> encodePng(const Image& image);
    bool writePng(const std::filesystem::path& path, const Image& image);
} //namespace vlx::editor

#endif //VLX_EDITOR_IMAGE_HPP
