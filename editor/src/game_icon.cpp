#include "game_icon.hpp"

#include "linear_color.hpp"

#include "engine/assets/texture_data.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/math/math.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace vlx::editor
{
    static constexpr size_t k_channels = 4;

    namespace
    {
        struct PixelMix
        {
            size_t first{0};
            std::vector<float> weights;
        };
    } //namespace

    static float getWeight(float distance)
    {
        const float x = std::abs(distance);

        if(x < 1.0f)
            return (1.5f * x - 2.5f) * x * x + 1.0f;

        return x < 2.0f ? ((-0.5f * x + 2.5f) * x - 4.0f) * x + 2.0f : 0.0f;
    }

    static std::vector<PixelMix> makeMixes(uint32_t sourceSize, uint32_t size)
    {
        constexpr float k_radius = 2.0f;

        const float step = static_cast<float>(sourceSize) / static_cast<float>(size);
        const float stretch = std::max(step, 1.0f);
        const float last = static_cast<float>(sourceSize - 1);
        std::vector<PixelMix> mixes(size);

        for(uint32_t i = 0; i < size; ++i)
        {
            const float center = (static_cast<float>(i) + 0.5f) * step - 0.5f;
            const float from = std::clamp(std::ceil(center - k_radius * stretch), 0.0f, last);
            const float to = std::clamp(std::floor(center + k_radius * stretch), 0.0f, last);
            float sum = 0.0f;

            PixelMix& mix = mixes[i];
            mix.first = static_cast<size_t>(from);

            for(float position = from; position <= to; ++position)
            {
                mix.weights.push_back(getWeight((position - center) / stretch));
                sum += mix.weights.back();
            }

            for(float& weight : mix.weights)
                weight /= sum;
        }

        return mixes;
    }

    platform::IconPicture GameIcon::makePicture(std::span<const uint8_t> pixels, uint32_t width, uint32_t height, uint32_t side)
    {
        static const std::array<float, 256> linearValues = []
        {
            std::array<float, 256> values{};

            for(size_t i = 0; i < values.size(); ++i)
                values[i] = toLinear(ui::Color{static_cast<uint8_t>(i)}).x;

            return values;
        }();

        const uint32_t longSide = std::max(width, height);
        const auto fit = [&](uint32_t size) { return std::max(static_cast<uint32_t>((uint64_t{size} * side + longSide / 2) / longSide), 1u); };
        const uint32_t fittedWidth = fit(width);
        const uint32_t fittedHeight = fit(height);

        const std::vector<PixelMix> columns = makeMixes(width, fittedWidth);
        const std::vector<PixelMix> rows = makeMixes(height, fittedHeight);
        std::vector<math::Vec4> row(width);
        std::vector<math::Vec4> narrow(size_t{fittedWidth} * height);

        for(size_t y = 0; y < height; ++y)
        {
            for(size_t x = 0; x < width; ++x)
            {
                const uint8_t* pixel = &pixels[(y * width + x) * k_channels];
                const float alpha = static_cast<float>(pixel[3]) / 255.0f;
                row[x] = math::Vec4(linearValues[pixel[0]] * alpha, linearValues[pixel[1]] * alpha, linearValues[pixel[2]] * alpha, alpha);
            }

            for(size_t x = 0; x < fittedWidth; ++x)
            {
                math::Vec4 sum(0.0f);

                for(size_t i = 0; i < columns[x].weights.size(); ++i)
                    sum += row[columns[x].first + i] * columns[x].weights[i];

                narrow[y * fittedWidth + x] = sum;
            }
        }

        const size_t left = (side - fittedWidth) / 2;
        const size_t top = (side - fittedHeight) / 2;
        platform::IconPicture picture{side, std::vector<uint8_t>(size_t{side} * side * k_channels)};

        for(size_t y = 0; y < fittedHeight; ++y)
        {
            for(size_t x = 0; x < fittedWidth; ++x)
            {
                math::Vec4 sum(0.0f);

                for(size_t i = 0; i < rows[y].weights.size(); ++i)
                    sum += narrow[(rows[y].first + i) * fittedWidth + x] * rows[y].weights[i];

                const auto alpha = static_cast<uint8_t>(std::lround(std::clamp(sum.w, 0.0f, 1.0f) * 255.0f));

                if(alpha == 0)
                    continue;

                const ui::Color color = toSrgb(math::Vec3(sum.x, sum.y, sum.z) / sum.w);
                const std::array<uint8_t, k_channels> result{color.r, color.g, color.b, alpha};
                std::ranges::copy(result, &picture.pixels[((top + y) * side + left + x) * k_channels]);
            }
        }

        return picture;
    }

    GameIcon GameIcon::load(const std::filesystem::path& file)
    {
        constexpr std::array<uint32_t, 14> k_sidesOfWindows{16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, k_largestSide};

        engine::assets::TextureData texture;
        GameIcon icon;

        if(!engine::assets::loadTexture(file, texture))
            return icon;

        if(texture.format != gpu::Format::RGBA8Unorm)
        {
            VLX_ERROR("{} can not be an icon, use a PNG file", core::toUtf8(file));
            return icon;
        }

        const std::span<const uint8_t> pixels(reinterpret_cast<const uint8_t*>(texture.bytes.data()), texture.bytes.size());
        icon.sourceWidth = texture.width;
        icon.sourceHeight = texture.height;

        for(const uint32_t side : k_sidesOfWindows)
            icon.pictures.push_back(makePicture(pixels, texture.width, texture.height, side));

        return icon;
    }
} //namespace vlx::editor
