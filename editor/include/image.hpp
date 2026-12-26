#ifndef VLX_EDITOR_IMAGE_HPP
#define VLX_EDITOR_IMAGE_HPP

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace vlx::editor
{
    struct Image
    {
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> rgb;
    };

    struct ImageDifference
    {
        uint64_t pixels{0};
        uint32_t largest{0};
    };

    Image shrinkToWidth(const Image& image, uint32_t maxWidth);
    std::optional<ImageDifference> compareImages(const Image& first, const Image& second);

    std::vector<uint8_t> encodePng(const Image& image);
    bool writePng(const std::filesystem::path& path, const Image& image);
    std::optional<Image> readPng(const std::filesystem::path& path);
} //namespace vlx::editor

#endif //VLX_EDITOR_IMAGE_HPP
