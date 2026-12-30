#include "vellumix/ui/bitmap.hpp"

#include "srgb.hpp"
#include "texture_id.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <utility>

namespace vlx::ui
{
    static constexpr size_t k_channels = 4;

    template<typename T, size_t Count, typename Convert>
    static std::array<T, Count> makeTable(const Convert& convert)
    {
        std::array<T, Count> table{};

        for(size_t i = 0; i < Count; ++i)
            table[i] = static_cast<T>(convert(math::Vec3(static_cast<float>(i) / static_cast<float>(Count - 1))).x);

        return table;
    }

    static void averagePixels(const std::array<const uint8_t*, 4>& pixels, uint8_t* result)
    {
        constexpr size_t k_steps = 4096;
        constexpr float k_smallestWeight = 0.001f;

        static const auto linearColors = makeTable<float, 256>([](math::Vec3 color) { return toLinear(color); });
        static const auto srgbColors = makeTable<uint8_t, k_steps>([](math::Vec3 color) { return toSrgb(color) * 255.0f + 0.5f; });

        math::Vec3 color(0.0f);
        float alpha = 0.0f;
        float weights = 0.0f;

        for(const uint8_t* pixel : pixels)
        {
            const float weight = static_cast<float>(pixel[3]) + k_smallestWeight;
            color += math::Vec3(linearColors[pixel[0]], linearColors[pixel[1]], linearColors[pixel[2]]) * weight;
            alpha += static_cast<float>(pixel[3]);
            weights += weight;
        }

        for(int channel = 0; channel < 3; ++channel)
        {
            const float step = color[channel] / weights * static_cast<float>(k_steps - 1) + 0.5f;
            result[channel] = srgbColors[std::min(static_cast<size_t>(step), k_steps - 1)];
        }

        result[3] = static_cast<uint8_t>(alpha / 4.0f + 0.5f);
    }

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

    uint32_t Bitmap::getMipLevels() const
    {
        return static_cast<uint32_t>(std::bit_width(std::max(m_width, m_height)));
    }

    std::vector<uint8_t> Bitmap::makeMipmaps() const
    {
        const uint32_t levels = getMipLevels();
        size_t total = 0;

        for(uint32_t level = 0; level < levels; ++level)
            total += size_t(std::max(m_width >> level, 1u)) * std::max(m_height >> level, 1u) * k_channels;

        std::vector<uint8_t> result(total);
        std::ranges::copy(m_pixels, result.begin());

        const uint8_t* source = result.data();
        uint8_t* target = result.data() + m_pixels.size();

        for(uint32_t level = 1; level < levels; ++level)
        {
            const size_t sourceWidth = std::max(m_width >> (level - 1), 1u);
            const size_t sourceHeight = std::max(m_height >> (level - 1), 1u);
            const size_t width = std::max(m_width >> level, 1u);
            const size_t height = std::max(m_height >> level, 1u);
            uint8_t* pixel = target;

            for(size_t y = 0; y < height; ++y)
            {
                const uint8_t* top = source + y * 2 * sourceWidth * k_channels;
                const uint8_t* bottom = source + std::min(y * 2 + 1, sourceHeight - 1) * sourceWidth * k_channels;

                for(size_t x = 0; x < width; ++x, pixel += k_channels)
                {
                    const size_t left = x * 2 * k_channels;
                    const size_t right = std::min(x * 2 + 1, sourceWidth - 1) * k_channels;
                    averagePixels({top + left, top + right, bottom + left, bottom + right}, pixel);
                }
            }

            source = std::exchange(target, pixel);
        }

        return result;
    }

    uint64_t Bitmap::getTextureId() const
    {
        return m_textureId;
    }
} //namespace vlx::ui
