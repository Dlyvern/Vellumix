#include "engine/assets/texture_picture.hpp"

#include "engine/assets/texture_data.hpp"

#include "assets/texture_compressor.hpp"
#include "assets/texture_decoder.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

namespace vlx::engine::assets
{
    using Pixel = TextureCompressor::Pixel;

    static TexturePicture makePicture(TextureCompressor::Image image, uint32_t side)
    {
        const TextureCompressor compressor({.kind = TextureKind::Color, .compressed = false});
        std::vector<Pixel> pixels;

        while(std::max(image.width, image.height) / 2 >= std::max(side, 1u))
        {
            pixels = compressor.shrink(image);
            image = {std::max(1u, image.width / 2), std::max(1u, image.height / 2), pixels};
        }

        TexturePicture picture;
        picture.width = image.width;
        picture.height = image.height;
        picture.pixels.reserve(image.pixels.size() * sizeof(Pixel));

        for(const Pixel& pixel : image.pixels)
            picture.pixels.insert(picture.pixels.end(), {pixel[0], pixel[1], pixel[2], uint8_t{255}});

        return picture;
    }

    bool loadTexturePicture(const std::filesystem::path& path, uint32_t side, TexturePicture& out)
    {
        TextureData layout;

        if(!loadTextureLayout(path, layout))
            return false;

        const MipLevel& smallest = layout.mipmaps.back();
        const uint32_t largestSide = std::max({side * 2, smallest.width + 1, smallest.height + 1}) - 1;
        TextureData texture;

        if(!loadSmallTexture(path, largestSide, texture) && !loadTexture(path, texture))
            return false;

        size_t level = 0;

        while(level + 1 < texture.mipmaps.size() && std::max(texture.mipmaps[level + 1].width, texture.mipmaps[level + 1].height) >= side)
            ++level;

        const TextureData decoded = decodeLevel(std::move(texture), level);
        const std::span<const Pixel> pixels(reinterpret_cast<const Pixel*>(decoded.bytes.data()), size_t{decoded.width} * decoded.height);

        out = makePicture({decoded.width, decoded.height, pixels}, side);
        out.sourceWidth = layout.width;
        out.sourceHeight = layout.height;
        return true;
    }

    TexturePicture shrinkPicture(const TexturePicture& picture, uint32_t side)
    {
        const std::span<const Pixel> pixels(reinterpret_cast<const Pixel*>(picture.pixels.data()), size_t{picture.width} * picture.height);

        TexturePicture small = makePicture({picture.width, picture.height, pixels}, side);
        small.sourceWidth = picture.sourceWidth;
        small.sourceHeight = picture.sourceHeight;
        return small;
    }
} //namespace vlx::engine::assets
