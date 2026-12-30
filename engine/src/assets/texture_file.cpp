#include "assets/texture_file.hpp"

#include <algorithm>
#include <vector>

namespace vlx::engine::assets
{
    uint32_t TextureFile::findLevel(uint32_t largestSide) const
    {
        const auto fits = [largestSide](const MipLevel& level) { return std::max(level.width, level.height) <= largestSide; };
        const auto first = std::ranges::find_if(layout.mipmaps, fits);
        const auto level = static_cast<uint32_t>(first - layout.mipmaps.begin());

        return std::min(level, static_cast<uint32_t>(layout.mipmaps.size() - 1));
    }

    uint64_t TextureFile::getBytes(uint32_t firstLevel) const
    {
        const MipLevel& last = layout.mipmaps.back();
        return last.offset + last.size - layout.mipmaps[firstLevel].offset;
    }

    FilePlace TextureFile::getPlace(uint32_t firstLevel) const
    {
        return {path, offset + layout.mipmaps[firstLevel].offset, getBytes(firstLevel)};
    }

    std::optional<TextureData> TextureFile::load(uint32_t firstLevel) const
    {
        const FilePlace place = getPlace(firstLevel);

        BinaryReader reader(place.path);
        reader.skip(place.offset);
        const std::vector<std::byte> bytes = reader.readValues<std::byte>(place.size);

        return reader.isGood() ? unpack(firstLevel, bytes) : std::nullopt;
    }

    std::optional<TextureData> TextureFile::unpack(uint32_t firstLevel, std::span<const std::byte> bytes) const
    {
        if(bytes.size() != getBytes(firstLevel) || readFileStamp(path) != stamp)
            return std::nullopt;

        const uint64_t skipped = layout.mipmaps[firstLevel].offset;

        TextureData texture;
        texture.format = layout.format;
        texture.width = layout.mipmaps[firstLevel].width;
        texture.height = layout.mipmaps[firstLevel].height;
        texture.mipmaps.assign(layout.mipmaps.begin() + firstLevel, layout.mipmaps.end());
        texture.bytes.assign(bytes.begin(), bytes.end());

        for(MipLevel& level : texture.mipmaps)
            level.offset -= skipped;

        return texture;
    }
} //namespace vlx::engine::assets
