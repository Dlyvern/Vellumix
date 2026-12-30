#include "pack/pack_texture.hpp"

#include "assets/binary_file.hpp"
#include "pack/pack_file.hpp"

#include <cstdint>
#include <span>

namespace vlx::engine
{
    std::vector<std::byte> writePackTexture(const assets::TextureData& texture)
    {
        std::vector<std::byte> bytes;
        assets::BinaryWriter writer(bytes);

        writer.write(static_cast<uint32_t>(texture.format));
        writer.write(texture.width);
        writer.write(texture.height);
        writer.write(texture.depth);
        writer.writeArray(std::span<const assets::MipLevel>(texture.mipmaps));
        writer.writeArray(std::span<const std::byte>(texture.bytes));
        writer.finish();
        return bytes;
    }

    std::optional<assets::TextureFile> findPackTexture(const PackFile& pack, std::string_view name)
    {
        const std::optional<FilePlace> place = pack.find(name);
        const std::optional<assets::FileStamp> stamp = place ? assets::readFileStamp(place->path) : std::nullopt;

        if(!stamp)
            return std::nullopt;

        assets::BinaryReader reader(place->path);
        reader.skip(place->offset);

        assets::TextureFile file;
        file.path = place->path;
        file.stamp = *stamp;
        file.layout.format = static_cast<gpu::Format>(reader.read<uint32_t>());
        file.layout.width = reader.read<uint32_t>();
        file.layout.height = reader.read<uint32_t>();
        file.layout.depth = reader.read<uint32_t>();
        file.layout.mipmaps = reader.readArray<assets::MipLevel>();

        const uint64_t size = reader.read<uint64_t>();
        file.offset = reader.getPosition();

        if(!reader.isGood() || file.layout.mipmaps.empty())
            return std::nullopt;

        const assets::MipLevel& last = file.layout.mipmaps.back();
        const bool isInside = file.offset + size <= place->offset + place->size;
        return isInside && last.offset + last.size == size ? std::optional(std::move(file)) : std::nullopt;
    }
} //namespace vlx::engine
