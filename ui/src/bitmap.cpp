#include "vellumix/ui/bitmap.hpp"

#include "texture_id.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

#include <cstddef>
#include <fstream>
#include <iterator>
#include <utility>

namespace vlx::ui
{
    std::unique_ptr<Bitmap> Bitmap::load(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        const std::vector<uint8_t> file{std::istreambuf_iterator<char>(stream), {}};

        if(file.empty())
        {
            VLX_ERROR("Failed to read image: {}", core::toUtf8(path));
            return nullptr;
        }

        int width = 0;
        int height = 0;
        int channels = 0;
        stbi_uc* data = stbi_load_from_memory(file.data(), static_cast<int>(file.size()), &width, &height, &channels, STBI_rgb_alpha);

        if(!data)
        {
            VLX_ERROR("Failed to load image {}: {}", core::toUtf8(path), stbi_failure_reason());
            return nullptr;
        }

        std::vector<uint8_t> pixels(data, data + size_t(width) * size_t(height) * 4);
        stbi_image_free(data);

        return create(static_cast<uint32_t>(width), static_cast<uint32_t>(height), std::move(pixels));
    }

    std::unique_ptr<Bitmap> Bitmap::create(uint32_t width, uint32_t height, std::vector<uint8_t> pixels)
    {
        if(width == 0 || height == 0 || pixels.size() != size_t(width) * height * 4)
        {
            VLX_ERROR("Invalid bitmap: {}x{} with {} bytes", width, height, pixels.size());
            return nullptr;
        }

        return std::unique_ptr<Bitmap>(new Bitmap(width, height, std::move(pixels)));
    }

    Bitmap::Bitmap(uint32_t width, uint32_t height, std::vector<uint8_t> pixels) : m_pixels(std::move(pixels)), m_width(width), m_height(height), m_textureId(makeTextureId())
    {

    }

    uint32_t Bitmap::getWidth() const
    {
        return m_width;
    }

    uint32_t Bitmap::getHeight() const
    {
        return m_height;
    }

    const std::vector<uint8_t>& Bitmap::getPixels() const
    {
        return m_pixels;
    }

    uint64_t Bitmap::getTextureId() const
    {
        return m_textureId;
    }
} //namespace vlx::ui
