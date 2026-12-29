#include "assets/texture_decoder.hpp"

#include "transcoder/basisu_transcoder.h"
#include "transcoder/basisu_transcoder_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace vlx::engine::assets
{
    static constexpr uint32_t k_blockSide = 4;
    static constexpr size_t k_pixelBytes = 4;

    using Block = std::array<basist::color_rgba, k_blockSide * k_blockSide>;

    static void addNormalHeight(Block& block)
    {
        for(basist::color_rgba& pixel : block)
        {
            const float x = pixel.r / 127.5f - 1.0f;
            const float y = pixel.g / 127.5f - 1.0f;
            const float z = std::sqrt(std::max(0.0f, 1.0f - x * x - y * y));

            pixel.b = static_cast<uint8_t>(std::lround((z + 1.0f) * 127.5f));
            pixel.a = 255;
        }
    }

    static void decodeBlock(gpu::Format format, const std::byte* bytes, Block& block)
    {
        switch(format)
        {
            case gpu::Format::BC1Unorm:
            case gpu::Format::BC1Srgb:
                basist::bcu::unpack_bc1(bytes, block.data(), true);
                break;
            case gpu::Format::BC3Unorm:
            case gpu::Format::BC3Srgb:
                basist::bcu::unpack_bc3(bytes, block.data());
                break;
            case gpu::Format::BC5Unorm:
                basist::bcu::unpack_bc5(bytes, block.data());
                addNormalHeight(block);
                break;
            default:
                if(!basist::bc7u::unpack_bc7(bytes, block.data()))
                    block.fill(basist::color_rgba(0, 0, 0, 255));
                break;
        }
    }

    TextureData decodeLevel(TextureData texture, size_t level)
    {
        const bool isDecoded = texture.format == gpu::Format::RGBA8Unorm;

        if(isDecoded && texture.mipmaps.size() == 1)
            return texture;

        const MipLevel& mip = texture.mipmaps[level];
        const std::byte* source = texture.bytes.data() + mip.offset;
        const uint64_t size = uint64_t{mip.width} * mip.height * k_pixelBytes;

        TextureData out;
        out.format = gpu::Format::RGBA8Unorm;
        out.width = mip.width;
        out.height = mip.height;
        out.mipmaps = {MipLevel{mip.width, mip.height, 1, 0, size}};

        if(isDecoded)
        {
            out.bytes.assign(source, source + size);
            return out;
        }

        out.bytes.resize(size);

        const uint32_t columns = (mip.width + k_blockSide - 1) / k_blockSide;
        const uint32_t rows = (mip.height + k_blockSide - 1) / k_blockSide;
        const uint64_t blockBytes = mip.size / (uint64_t{columns} * rows);

        Block block;

        for(uint32_t row = 0; row < rows; ++row)
        {
            for(uint32_t column = 0; column < columns; ++column)
            {
                decodeBlock(texture.format, source + (uint64_t{row} * columns + column) * blockBytes, block);

                const uint32_t left = column * k_blockSide;
                const uint32_t top = row * k_blockSide;
                const size_t lineBytes = std::min(k_blockSide, mip.width - left) * k_pixelBytes;

                for(uint32_t line = 0; line < std::min(k_blockSide, mip.height - top); ++line)
                    std::memcpy(out.bytes.data() + (uint64_t{top + line} * mip.width + left) * k_pixelBytes, block.data() + line * k_blockSide, lineBytes);
            }
        }

        return out;
    }
} //namespace vlx::engine::assets
