#ifndef VLX_EDITOR_IMAGE_HPP
#define VLX_EDITOR_IMAGE_HPP

#include <cstdint>
#include <vector>

namespace vlx::editor
{
    struct Image
    {
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> rgb;
    };

    Image shrinkToWidth(const Image& image, uint32_t maxWidth);

    std::vector<uint8_t> encodePng(const Image& image);
} //namespace vlx::editor

#endif //VLX_EDITOR_IMAGE_HPP
