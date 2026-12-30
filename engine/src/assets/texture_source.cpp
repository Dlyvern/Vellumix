#include "assets/texture_source.hpp"

#include "assets/binary_file.hpp"
#include "assets/texture_decoder.hpp"

#include "engine/assets/asset_database.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <map>
#include <utility>

namespace vlx::engine::assets
{
    static constexpr size_t k_pixelBytes = 4;

    struct Neighbours
    {
        size_t first{0};
        size_t second{0};
        float share{0.0f};
    };

    static std::vector<Neighbours> findNeighbours(uint32_t count, uint32_t sourceCount)
    {
        std::vector<Neighbours> neighbours(count);

        for(uint32_t i = 0; i < count; ++i)
        {
            const double center = (i + 0.5) * sourceCount / count - 0.5;
            const double before = std::floor(center);
            const size_t first = static_cast<size_t>(before + sourceCount) % sourceCount;

            neighbours[i] = {first, (first + 1) % sourceCount, static_cast<float>(center - before)};
        }

        return neighbours;
    }

    static void copyChannel(const TextureData& from, size_t channel, TextureData& to)
    {
        const std::vector<Neighbours> columns = findNeighbours(to.width, from.width);
        const std::vector<Neighbours> rows = findNeighbours(to.height, from.height);

        for(uint32_t y = 0; y < to.height; ++y)
        {
            const Neighbours& row = rows[y];
            const std::byte* upper = from.bytes.data() + row.first * from.width * k_pixelBytes + channel;
            const std::byte* lower = from.bytes.data() + row.second * from.width * k_pixelBytes + channel;
            std::byte* out = to.bytes.data() + size_t{y} * to.width * k_pixelBytes + channel;

            for(uint32_t x = 0; x < to.width; ++x)
            {
                const Neighbours& column = columns[x];

                const auto mix = [&column](const std::byte* line)
                {
                    const float first = std::to_integer<uint8_t>(line[column.first * k_pixelBytes]);
                    const float second = std::to_integer<uint8_t>(line[column.second * k_pixelBytes]);
                    return first + (second - first) * column.share;
                };

                const float top = mix(upper);
                const float value = top + (mix(lower) - top) * row.share;
                out[size_t{x} * k_pixelBytes] = static_cast<std::byte>(static_cast<uint8_t>(value + 0.5f));
            }
        }
    }

    static void fillChannel(TextureData& texture, size_t channel, std::byte value)
    {
        for(size_t offset = channel; offset < texture.bytes.size(); offset += k_pixelBytes)
            texture.bytes[offset] = value;
    }

    std::vector<std::filesystem::path> TextureSource::getFiles() const
    {
        if(!channels)
            return {path};

        std::vector<std::filesystem::path> files;

        for(const std::filesystem::path& file : *channels)
        {
            if(!file.empty() && std::ranges::find(files, file) == files.end())
                files.push_back(file);
        }

        return files;
    }

    uint64_t TextureSource::getFileBytes() const
    {
        if(ready)
            return ready->getBytes(0);

        uint64_t bytes = 0;

        for(const std::filesystem::path& file : getFiles())
        {
            if(const std::optional<FileStamp> stamp = readFileStamp(file))
                bytes += stamp->size;
        }

        return bytes;
    }

    uint32_t TextureSource::findMaximumSize(const AssetDatabase& database) const
    {
        const std::vector<std::filesystem::path> files = getFiles();
        const bool isLimited = std::ranges::any_of(files, [&database](const std::filesystem::path& file) { return database.getTextureSettings(file).maximumSize != k_fullSize; });

        if(!isLimited)
            return k_fullSize;

        if(!channels)
            return database.getTextureSettings(path).maximumSize;

        uint32_t largest = 1;

        for(const std::filesystem::path& file : files)
        {
            TextureData layout;

            if(loadTextureLayout(file, layout))
                largest = std::max(largest, std::min(database.getTextureSettings(file).maximumSize, std::bit_ceil(std::max(layout.width, layout.height))));
        }

        return largest;
    }

    gpu::TextureTiling TextureSource::findTiling(const AssetDatabase& database) const
    {
        bool sideways = false;
        bool upDown = false;

        for(const std::filesystem::path& file : getFiles())
        {
            const gpu::TextureTiling tiling = database.getTextureSettings(file).tiling;
            sideways |= gpu::repeatsSideways(tiling);
            upDown |= gpu::repeatsUpDown(tiling);
        }

        return gpu::makeTiling(sideways, upDown);
    }

    bool TextureSource::isAlwaysFullSize(const AssetDatabase& database) const
    {
        return std::ranges::any_of(getFiles(), [&database](const std::filesystem::path& file) { return database.getTextureSettings(file).alwaysFullSize; });
    }

    bool TextureSource::load(TextureData& out) const
    {
        return channels ? combine(*channels, out) : loadTexture(path, out);
    }

    bool TextureSource::combine(const Channels& channels, TextureData& out)
    {
        constexpr std::array<std::byte, 3> k_unreadable{std::byte{255}, std::byte{128}, std::byte{0}};
        constexpr std::byte k_unused{255};

        std::map<std::filesystem::path, std::optional<TextureData>> textures;
        uint32_t width = 0;
        uint32_t height = 0;

        for(const std::filesystem::path& file : channels)
        {
            if(file.empty() || textures.contains(file))
                continue;

            std::optional<TextureData>& texture = textures[file];
            TextureData loaded;

            if(!loadTexture(file, loaded))
                continue;

            width = std::max(width, loaded.width);
            height = std::max(height, loaded.height);
            texture = decodeLevel(std::move(loaded), 0);
        }

        if(width == 0 || height == 0)
            return false;

        const uint64_t size = uint64_t{width} * height * k_pixelBytes;

        TextureData combined;
        combined.format = gpu::Format::RGBA8Unorm;
        combined.width = width;
        combined.height = height;
        combined.mipmaps = {MipLevel{width, height, 1, 0, size}};
        combined.bytes.assign(size, k_unused);

        for(size_t channel = 0; channel < channels.size(); ++channel)
        {
            if(channels[channel].empty())
                continue;

            if(const std::optional<TextureData>& texture = textures.at(channels[channel]))
                copyChannel(*texture, channel, combined);
            else
                fillChannel(combined, channel, k_unreadable[channel]);
        }

        out = std::move(combined);
        return true;
    }
} //namespace vlx::engine::assets
