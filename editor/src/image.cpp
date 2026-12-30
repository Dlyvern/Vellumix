#include "image.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"

#include <algorithm>
#include <cstddef>
#include <fstream>

namespace vlx::editor
{
    namespace
    {
        constexpr uint32_t k_channels = 3;
    } //namespace

    Image shrinkToWidth(const Image& image, uint32_t maxWidth)
    {
        if(maxWidth == 0 || image.width <= maxWidth || image.height == 0)
            return image;

        Image result;
        result.width = maxWidth;
        result.height = std::max(static_cast<uint32_t>(uint64_t(image.height) * maxWidth / image.width), 1u);
        result.rgb.resize(size_t(result.width) * result.height * k_channels);

        for(uint32_t y = 0; y < result.height; ++y)
        {
            const uint32_t top = static_cast<uint32_t>(uint64_t(y) * image.height / result.height);
            const uint32_t bottom = std::max(static_cast<uint32_t>(uint64_t(y + 1) * image.height / result.height), top + 1);

            for(uint32_t x = 0; x < result.width; ++x)
            {
                const uint32_t left = static_cast<uint32_t>(uint64_t(x) * image.width / result.width);
                const uint32_t right = std::max(static_cast<uint32_t>(uint64_t(x + 1) * image.width / result.width), left + 1);
                const uint32_t count = (right - left) * (bottom - top);

                for(uint32_t channel = 0; channel < k_channels; ++channel)
                {
                    uint32_t sum = 0;

                    for(uint32_t sourceY = top; sourceY < bottom; ++sourceY)
                    {
                        for(uint32_t sourceX = left; sourceX < right; ++sourceX)
                            sum += image.rgb[(size_t(sourceY) * image.width + sourceX) * k_channels + channel];
                    }

                    result.rgb[(size_t(y) * result.width + x) * k_channels + channel] = static_cast<uint8_t>((sum + count / 2) / count);
                }
            }
        }

        return result;
    }

    Image cutOut(const Image& image, const ImageArea& area)
    {
        const uint32_t left = std::min(area.left, image.width);
        const uint32_t top = std::min(area.top, image.height);

        Image result;
        result.width = std::min(area.width, image.width - left);
        result.height = std::min(area.height, image.height - top);
        result.rgb.reserve(size_t(result.width) * result.height * k_channels);

        for(uint32_t y = 0; y < result.height; ++y)
        {
            const auto row = image.rgb.begin() + static_cast<ptrdiff_t>((size_t(top + y) * image.width + left) * k_channels);
            result.rgb.insert(result.rgb.end(), row, row + static_cast<ptrdiff_t>(size_t(result.width) * k_channels));
        }

        return result;
    }

    std::vector<uint8_t> encodePng(const Image& image)
    {
        std::vector<uint8_t> png;

        auto write = [](void* context, void* data, int size)
        {
            auto& output = *static_cast<std::vector<uint8_t>*>(context);
            const auto* bytes = static_cast<const uint8_t*>(data);
            output.insert(output.end(), bytes, bytes + size);
        };

        if(!stbi_write_png_to_func(write, &png, static_cast<int>(image.width), static_cast<int>(image.height), k_channels, image.rgb.data(), static_cast<int>(image.width * k_channels)))
            png.clear();

        return png;
    }

    bool writePng(const std::filesystem::path& path, const Image& image)
    {
        const std::vector<uint8_t> png = encodePng(image);

        if(png.empty())
            return false;

        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
        file.close();
        return file.good();
    }
} //namespace vlx::editor
