#include "assets/texture_compressor.hpp"

#include "encoder/basisu_bc15_spmd.h"
#include "encoder/basisu_enc.h"
#include "transcoder/basisu_transcoder_internal.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numeric>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr uint32_t k_blockSize = 4;
        constexpr uint32_t k_blockPixels = k_blockSize * k_blockSize;
        constexpr uint32_t k_blockBytes = 16;
    } //namespace

    TextureCompressor::TextureCompressor(const TextureImport& settings) : m_settings(settings)
    {
        static const bool ready = []
        {
            basisu::basisu_encoder_init();
            basisu::bc_spmd::init();
            return true;
        }();

        static_cast<void>(ready);
    }

    TextureData TextureCompressor::convert(const TextureData& image) const
    {
        TextureData out;
        out.format = getFormat(m_settings);
        out.width = image.width;
        out.height = image.height;
        out.mipmaps = getMipmaps(out.format, image.width, image.height);
        out.bytes.resize(out.mipmaps.back().offset + out.mipmaps.back().size);

        const auto* source = reinterpret_cast<const Pixel*>(image.bytes.data());
        Image current{image.width, image.height, {source, static_cast<size_t>(image.width) * image.height}};
        std::vector<Pixel> pixels;

        if(m_settings.flipGreen)
        {
            pixels = flipGreen(current);
            current.pixels = pixels;
        }

        const bool keepsCoverage = m_settings.kind == TextureKind::Cutout;
        const double coverage = keepsCoverage ? getCoverage(current) : 0.0;

        AlphaMap alphaMap;
        std::iota(alphaMap.begin(), alphaMap.end(), uint8_t{0});

        for(size_t level = 0; level < out.mipmaps.size(); ++level)
        {
            const MipLevel& mip = out.mipmaps[level];

            if(level > 0)
            {
                pixels = shrink(current);
                current = {mip.width, mip.height, pixels};

                if(keepsCoverage)
                    alphaMap = makeAlphaMap(current, coverage);
            }

            if(m_settings.compressed)
                encode(current, alphaMap, out.bytes.data() + mip.offset);
            else
                copy(current, alphaMap, out.bytes.data() + mip.offset);
        }

        return out;
    }

    gpu::Format TextureCompressor::getFormat(const TextureImport& settings)
    {
        if(!settings.compressed)
            return gpu::Format::RGBA8Unorm;

        return settings.kind == TextureKind::Normal ? gpu::Format::BC5Unorm : gpu::Format::BC7Unorm;
    }

    std::vector<MipLevel> TextureCompressor::getMipmaps(gpu::Format format, uint32_t width, uint32_t height)
    {
        const bool hasBlocks = format != gpu::Format::RGBA8Unorm;
        const uint32_t side = hasBlocks ? k_blockSize : 1;
        const uint32_t bytes = hasBlocks ? k_blockBytes : static_cast<uint32_t>(sizeof(Pixel));

        std::vector<MipLevel> mipmaps(std::bit_width(std::max({width, height, 1u})));
        uint64_t offset = 0;

        for(size_t level = 0; level < mipmaps.size(); ++level)
        {
            MipLevel& mip = mipmaps[level];
            mip.width = std::max(1u, width >> level);
            mip.height = std::max(1u, height >> level);

            const uint64_t columns = (uint64_t{mip.width} + side - 1) / side;
            const uint64_t rows = (uint64_t{mip.height} + side - 1) / side;

            mip.offset = offset;
            mip.size = columns * rows * bytes;
            offset += mip.size;
        }

        return mipmaps;
    }

    const TextureCompressor::ColorTables& TextureCompressor::getColorTables()
    {
        static const ColorTables tables = []
        {
            ColorTables made;

            for(size_t i = 0; i < made.toLinear.size(); ++i)
            {
                const double value = i / 255.0;
                const double linear = value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
                made.toLinear[i] = static_cast<uint16_t>(std::lround(linear * 65535.0));
            }

            for(size_t i = 0; i < made.toSrgb.size(); ++i)
            {
                const double value = i / 65535.0;
                const double srgb = value <= 0.0031308 ? value * 12.92 : 1.055 * std::pow(value, 1.0 / 2.4) - 0.055;
                made.toSrgb[i] = static_cast<uint8_t>(std::lround(srgb * 255.0));
            }

            return made;
        }();

        return tables;
    }

    TextureCompressor::Pixel TextureCompressor::mixData(std::span<const Pixel, 4> pixels)
    {
        Pixel mixed;

        for(size_t channel = 0; channel < mixed.size(); ++channel)
            mixed[channel] = static_cast<uint8_t>((pixels[0][channel] + pixels[1][channel] + pixels[2][channel] + pixels[3][channel] + 2) / 4);

        return mixed;
    }

    TextureCompressor::Pixel TextureCompressor::mixNormal(std::span<const Pixel, 4> pixels)
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        for(const Pixel& pixel : pixels)
        {
            const float pixelX = pixel[0] / 127.5f - 1.0f;
            const float pixelY = pixel[1] / 127.5f - 1.0f;

            x += pixelX;
            y += pixelY;
            z += std::sqrt(std::max(0.0f, 1.0f - pixelX * pixelX - pixelY * pixelY));
        }

        const float length = std::sqrt(x * x + y * y + z * z);
        const float scale = length > 0.0f ? 1.0f / length : 0.0f;

        const auto toByte = [](float value)
        {
            return static_cast<uint8_t>(std::clamp((value + 1.0f) * 127.5f + 0.5f, 0.0f, 255.0f));
        };

        return {toByte(x * scale), toByte(y * scale), toByte(z * scale), 255};
    }

    TextureCompressor::Pixel TextureCompressor::mixColor(std::span<const Pixel, 4> pixels, bool weighByAlpha)
    {
        const ColorTables& tables = getColorTables();

        const uint32_t alpha = pixels[0][3] + pixels[1][3] + pixels[2][3] + pixels[3][3];
        const bool weighted = weighByAlpha && alpha > 0;
        const uint32_t total = weighted ? alpha : 4;

        Pixel mixed;

        for(size_t channel = 0; channel < 3; ++channel)
        {
            uint32_t sum = total / 2;

            for(const Pixel& pixel : pixels)
                sum += tables.toLinear[pixel[channel]] * (weighted ? pixel[3] : 1u);

            mixed[channel] = tables.toSrgb[sum / total];
        }

        mixed[3] = static_cast<uint8_t>((alpha + 2) / 4);
        return mixed;
    }

    std::vector<TextureCompressor::Pixel> TextureCompressor::flipGreen(const Image& image)
    {
        std::vector<Pixel> flipped(image.pixels.begin(), image.pixels.end());

        for(Pixel& pixel : flipped)
            pixel[1] = static_cast<uint8_t>(255 - pixel[1]);

        return flipped;
    }

    std::vector<TextureCompressor::Pixel> TextureCompressor::shrink(const Image& image) const
    {
        const uint32_t width = std::max(1u, image.width / 2);
        const uint32_t height = std::max(1u, image.height / 2);

        std::vector<Pixel> out(static_cast<size_t>(width) * height);

        for(uint32_t y = 0; y < height; ++y)
        {
            const Pixel* upper = image.pixels.data() + static_cast<size_t>(y) * 2 * image.width;
            const Pixel* lower = image.pixels.data() + static_cast<size_t>(std::min(y * 2 + 1, image.height - 1)) * image.width;
            Pixel* row = out.data() + static_cast<size_t>(y) * width;

            for(uint32_t x = 0; x < width; ++x)
            {
                const uint32_t left = x * 2;
                const uint32_t right = std::min(left + 1, image.width - 1);
                const std::array<Pixel, 4> pixels{upper[left], upper[right], lower[left], lower[right]};

                switch(m_settings.kind)
                {
                    case TextureKind::Normal: row[x] = mixNormal(pixels); break;
                    case TextureKind::Data: row[x] = mixData(pixels); break;
                    case TextureKind::Color: row[x] = mixColor(pixels, false); break;
                    case TextureKind::Cutout: row[x] = mixColor(pixels, true); break;
                }
            }
        }

        return out;
    }

    void TextureCompressor::encode(const Image& image, const AlphaMap& alphaMap, std::byte* blocks) const
    {
        const uint32_t columns = (image.width + k_blockSize - 1) / k_blockSize;
        const uint32_t rows = (image.height + k_blockSize - 1) / k_blockSize;

        std::vector<basisu::color_rgba> pixels(static_cast<size_t>(columns) * k_blockPixels);

        for(uint32_t row = 0; row < rows; ++row)
        {
            for(uint32_t line = 0; line < k_blockSize; ++line)
            {
                const uint32_t y = std::min(row * k_blockSize + line, image.height - 1);
                const Pixel* source = image.pixels.data() + static_cast<size_t>(y) * image.width;

                for(uint32_t x = 0; x < columns * k_blockSize; ++x)
                {
                    const Pixel& pixel = source[std::min(x, image.width - 1)];
                    const size_t index = static_cast<size_t>(x / k_blockSize) * k_blockPixels + line * k_blockSize + x % k_blockSize;

                    pixels[index].set(pixel[0], pixel[1], pixel[2], alphaMap[pixel[3]]);
                }
            }

            auto* out = reinterpret_cast<uint8_t*>(blocks) + static_cast<size_t>(row) * columns * k_blockBytes;

            if(m_settings.kind == TextureKind::Normal)
            {
                basisu::bc_spmd::encode_bc5(out, pixels.data(), columns, true, true);
                continue;
            }

            for(uint32_t column = 0; column < columns; ++column)
            {
                const auto* block = reinterpret_cast<const basist::color_rgba*>(pixels.data() + static_cast<size_t>(column) * k_blockPixels);
                basist::bc7f::fast_pack_bc7_auto_rgba(out + static_cast<size_t>(column) * k_blockBytes, block, basist::bc7f::cPackBC7FlagDefaultPartiallyAnalytical);
            }
        }
    }

    void TextureCompressor::copy(const Image& image, const AlphaMap& alphaMap, std::byte* out)
    {
        std::ranges::transform(image.pixels, reinterpret_cast<Pixel*>(out), [&alphaMap](const Pixel& pixel)
        {
            return Pixel{pixel[0], pixel[1], pixel[2], alphaMap[pixel[3]]};
        });
    }

    uint32_t TextureCompressor::getAlphaLimit() const
    {
        return static_cast<uint32_t>(std::clamp(std::ceil(m_settings.alphaCutoff * 255.0f), 1.0f, 255.0f));
    }

    double TextureCompressor::getCoverage(const Image& image) const
    {
        const uint32_t limit = getAlphaLimit();
        const auto covered = std::count_if(image.pixels.begin(), image.pixels.end(), [limit](const Pixel& pixel) { return pixel[3] >= limit; });

        return static_cast<double>(covered) / image.pixels.size();
    }

    TextureCompressor::AlphaMap TextureCompressor::makeAlphaMap(const Image& image, double coverage) const
    {
        std::array<size_t, 256> counts{};

        for(const Pixel& pixel : image.pixels)
            ++counts[pixel[3]];

        const uint32_t limit = getAlphaLimit();
        size_t covered = std::accumulate(counts.begin() + limit, counts.end(), size_t{0});

        uint32_t best = limit;
        double bestDifference = std::abs(static_cast<double>(covered) / image.pixels.size() - coverage);

        for(uint32_t alpha = limit - 1; alpha > 0; --alpha)
        {
            covered += counts[alpha];

            const double difference = std::abs(static_cast<double>(covered) / image.pixels.size() - coverage);

            if(difference < bestDifference)
            {
                best = alpha;
                bestDifference = difference;
            }
        }

        AlphaMap map;

        for(uint32_t alpha = 0; alpha < map.size(); ++alpha)
            map[alpha] = static_cast<uint8_t>(std::min(255u, (alpha * limit + best / 2) / best));

        return map;
    }
} //namespace vlx::engine::assets
