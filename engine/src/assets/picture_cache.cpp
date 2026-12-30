#include "engine/assets/picture_cache.hpp"

#include "engine/assets/texture_data.hpp"

#include "assets/binary_file.hpp"
#include "assets/texture_compressor.hpp"
#include "assets/texture_decoder.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <format>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::engine::assets
{
    static constexpr uint32_t k_magic = 0x50584C56;
    static constexpr uint32_t k_formatVersion = 5;
    static constexpr std::string_view k_extension = ".vlxpicture";

    PictureCache::PictureCache(const std::filesystem::path& cacheDirectory, const std::filesystem::path& assetsDirectory) : m_directory(cacheDirectory / "pictures"), m_assets(assetsDirectory)
    {

    }

    std::optional<TexturePicture> PictureCache::load(const std::filesystem::path& asset, uint64_t content) const
    {
        const std::string name = getName(asset);
        const std::filesystem::path file = getFile(name);
        std::error_code error;

        if(name.empty() || !std::filesystem::exists(file, error))
            return std::nullopt;

        BinaryReader reader(file);

        if(reader.read<uint32_t>() != k_magic || reader.read<uint32_t>() != k_formatVersion || reader.readText() != name || reader.read<uint64_t>() != content)
            return std::nullopt;

        TexturePicture picture;
        picture.width = reader.read<uint32_t>();
        picture.height = reader.read<uint32_t>();
        picture.sourceWidth = reader.read<uint32_t>();
        picture.sourceHeight = reader.read<uint32_t>();

        TextureData texture;
        texture.format = gpu::Format::BC7Unorm;
        texture.width = picture.width;
        texture.height = picture.height;
        texture.bytes = reader.readArray<std::byte>();
        texture.mipmaps = {TextureCompressor::getMipmaps(texture.format, texture.width, texture.height).front()};

        if(!reader.finish() || texture.bytes.size() != texture.mipmaps.front().size)
        {
            VLX_WARN("The saved picture of {} is damaged, making it again: {}", name, core::toUtf8(file));
            return std::nullopt;
        }

        const TextureData decoded = decodeLevel(std::move(texture), 0);
        picture.pixels.resize(decoded.bytes.size());
        std::ranges::transform(decoded.bytes, picture.pixels.begin(), [](std::byte value) { return std::to_integer<uint8_t>(value); });
        return picture;
    }

    bool PictureCache::save(const std::filesystem::path& asset, uint64_t content, const TexturePicture& picture) const
    {
        const std::string name = getName(asset);

        if(name.empty() || picture.pixels.empty())
            return false;

        TextureData image;
        image.format = gpu::Format::RGBA8Unorm;
        image.width = picture.width;
        image.height = picture.height;
        image.bytes.resize(picture.pixels.size());
        std::ranges::transform(picture.pixels, image.bytes.begin(), [](uint8_t value) { return std::byte{value}; });

        const TextureData texture = TextureCompressor({.kind = TextureKind::Color}).convert(image);
        const std::span<const std::byte> bytes(texture.bytes.data(), static_cast<size_t>(texture.mipmaps.front().size));

        BinaryWriter writer(getFile(name));
        writer.write(k_magic);
        writer.write(k_formatVersion);
        writer.writeText(name);
        writer.write(content);
        writer.write(picture.width);
        writer.write(picture.height);
        writer.write(picture.sourceWidth);
        writer.write(picture.sourceHeight);
        writer.writeArray(bytes);

        if(!writer.finish())
        {
            VLX_WARN("Failed to save the picture of {}", name);
            return false;
        }

        return true;
    }

    size_t PictureCache::removeOutdated() const
    {
        return removeOutdatedFiles(m_directory, [this](const std::filesystem::path& file)
        {
            if(file.extension() != k_extension)
                return false;

            BinaryReader reader(file);

            if(reader.read<uint32_t>() != k_magic || reader.read<uint32_t>() != k_formatVersion)
                return true;

            std::error_code error;
            return !std::filesystem::exists(m_assets / core::fromUtf8(reader.readText()), error) && !error;
        });
    }

    uint64_t PictureCache::readContent(std::span<const Source> sources)
    {
        uint64_t content = 0;

        for(const Source& source : sources)
        {
            const FileStamp stamp = readFileStamp(source.file).value_or(FileStamp{});
            const std::string name = core::toUtf8(source.file.filename());
            const uint8_t switches = static_cast<uint8_t>((source.settings.compressed.value_or(true) ? 1 : 0) | (source.settings.flipGreen ? 2 : 0));

            content = addToChecksum(content, name.data(), name.size());
            content = addToChecksum(content, &stamp, sizeof(stamp));
            content = addToChecksum(content, &switches, sizeof(switches));
            content = addToChecksum(content, &source.settings.maximumSize, sizeof(source.settings.maximumSize));
            content = addToChecksum(content, &source.settings.tiling, sizeof(source.settings.tiling));
        }

        return content;
    }

    std::filesystem::path PictureCache::getFile(const std::string& name) const
    {
        return m_directory / std::format("{:016x}{}", addToChecksum(0, name.data(), name.size()), k_extension);
    }

    std::string PictureCache::getName(const std::filesystem::path& asset) const
    {
        const std::filesystem::path relative = asset.lexically_normal().lexically_relative(m_assets.lexically_normal());
        return relative.empty() || *relative.begin() == ".." || *relative.begin() == "." ? std::string() : core::toUtf8(relative);
    }
} //namespace vlx::engine::assets
