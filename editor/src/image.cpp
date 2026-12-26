#include "image.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"
#include "stb_image.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>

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

    std::optional<Image> readPng(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        const std::vector<char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

        int width = 0;
        int height = 0;
        int channels = 0;

        const std::unique_ptr<stbi_uc, void(*)(void*)> pixels(
            stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()), &width, &height, &channels, k_channels), stbi_image_free);

        if(!pixels)
            return std::nullopt;

        Image image;
        image.width = static_cast<uint32_t>(width);
        image.height = static_cast<uint32_t>(height);
        image.rgb.assign(pixels.get(), pixels.get() + size_t(image.width) * image.height * k_channels);
        return image;
    }

    std::optional<ImageDifference> compareImages(const Image& first, const Image& second)
    {
        if(first.width != second.width || first.height != second.height)
            return std::nullopt;

        ImageDifference difference;

        for(size_t pixel = 0; pixel < first.rgb.size(); pixel += k_channels)
        {
            uint32_t largest = 0;

            for(size_t channel = pixel; channel < pixel + k_channels; ++channel)
                largest = std::max(largest, static_cast<uint32_t>(std::abs(int(first.rgb[channel]) - int(second.rgb[channel]))));

            difference.pixels += largest > 0;
            difference.largest = std::max(difference.largest, largest);
        }

        return difference;
    }
} //namespace vlx::editor
