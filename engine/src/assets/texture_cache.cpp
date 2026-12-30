#include "assets/texture_cache.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <format>
#include <ranges>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr uint32_t k_magic = 0x54584C56;
        constexpr uint32_t k_formatVersion = 2;
        constexpr std::string_view k_folder = "textures";
        constexpr std::string_view k_extension = ".vlxtexture";
        constexpr char k_channelEnd = '|';
        constexpr uint8_t k_compressed = 1;
        constexpr uint8_t k_flipGreen = 2;
    } //namespace

    TextureCache::TextureCache(const std::filesystem::path& cacheDirectory, const std::filesystem::path& assetsDirectory) : m_directory(cacheDirectory / k_folder), m_assets(assetsDirectory)
    {

    }

    std::optional<TextureCacheKey> TextureCache::makeKey(const TextureSource& source, const TextureImport& settings) const
    {
        TextureImport fullSize = settings;
        fullSize.maximumSize = k_fullSize;

        if(!source.channels)
            return makeFileKey(source.path, fullSize);

        TextureCacheKey combined{{}, {}, fullSize, TextureCompressor::getFormat(fullSize)};
        uint64_t stamps = 0;

        for(const std::filesystem::path& file : *source.channels)
        {
            if(!file.empty())
            {
                const std::optional<TextureCacheKey> key = makeFileKey(file, fullSize);

                if(!key)
                    return std::nullopt;

                combined.path += key->path;
                combined.source.size += key->source.size;
                stamps = addToChecksum(stamps, &key->source, sizeof(key->source));
            }

            combined.path += k_channelEnd;
        }

        combined.source.time = static_cast<int64_t>(stamps);
        return combined;
    }

    std::optional<TextureCacheKey> TextureCache::makeFileKey(const std::filesystem::path& source, const TextureImport& settings) const
    {
        if(m_assets.empty())
            return std::nullopt;

        std::error_code error;
        const std::filesystem::path file = std::filesystem::absolute(source, error).lexically_normal();
        const std::filesystem::path folder = std::filesystem::absolute(m_assets, error).lexically_normal();
        const std::filesystem::path relative = file.lexically_relative(folder);

        if(relative.empty() || *relative.begin() == "..")
            return std::nullopt;

        const std::optional<FileStamp> stamp = readFileStamp(file);

        if(!stamp)
            return std::nullopt;

        return TextureCacheKey{core::toUtf8(relative), *stamp, settings, TextureCompressor::getFormat(settings)};
    }

    bool TextureCache::load(const TextureCacheKey& key, TextureData& out) const
    {
        const std::filesystem::path file = getFile(key);

        std::error_code error;

        if(!std::filesystem::exists(file, error))
            return false;

        BinaryReader reader(file);
        TextureData texture;

        if(!readHeader(reader, key, texture))
            return false;

        texture.bytes = reader.readArray<std::byte>();

        const MipLevel& last = texture.mipmaps.back();

        if(!reader.finish() || texture.bytes.size() != last.offset + last.size)
        {
            VLX_WARN("Import cache of {} is damaged, importing it again: {}", key.path, core::toUtf8(file));
            return false;
        }

        out = std::move(texture);
        return true;
    }

    bool TextureCache::loadSmall(const TextureCacheKey& key, uint32_t largestSide, TextureData& out) const
    {
        BinaryReader reader(getFile(key));
        TextureData texture;

        if(!readHeader(reader, key, texture))
            return false;

        const uint64_t size = reader.readCount(sizeof(std::byte));
        const uint64_t skipped = removeLargeLevels(texture, largestSide);

        if(texture.mipmaps.empty() || size != skipped + texture.mipmaps.back().offset + texture.mipmaps.back().size)
            return false;

        reader.skip(skipped);
        texture.bytes = reader.readValues<std::byte>(static_cast<size_t>(size - skipped));

        if(!reader.isGood())
            return false;

        out = std::move(texture);
        return true;
    }

    bool TextureCache::save(const TextureCacheKey& key, const TextureData& texture) const
    {
        const std::filesystem::path file = getFile(key);

        BinaryWriter writer(file);
        writer.write(k_magic);
        writer.write(k_formatVersion);
        writeKey(writer, key);
        writer.write(texture.width);
        writer.write(texture.height);
        writer.writeArray(std::span<const std::byte>(texture.bytes));

        if(!writer.finish())
        {
            VLX_WARN("Failed to save {} in the import cache: {}", key.path, core::toUtf8(file));
            return false;
        }

        return true;
    }

    std::optional<TextureFile> TextureCache::find(const TextureCacheKey& key) const
    {
        TextureFile file;
        file.path = getFile(key);

        BinaryReader reader(file.path);

        if(!readHeader(reader, key, file.layout) || reader.readCount(sizeof(std::byte)) != file.getBytes(0))
            return std::nullopt;

        const std::optional<FileStamp> stamp = readFileStamp(file.path);

        if(!stamp)
            return std::nullopt;

        file.stamp = *stamp;
        file.offset = reader.getPosition();
        return file;
    }

    size_t TextureCache::removeOutdated() const
    {
        return removeOutdatedFiles(m_directory, [this](const std::filesystem::path& file)
        {
            if(file.extension() != k_extension)
                return false;

            BinaryReader reader(file);

            if(reader.read<uint32_t>() != k_magic || reader.read<uint32_t>() != k_formatVersion)
                return true;

            const TextureCacheKey key = readKey(reader);

            for(const auto part : std::views::split(key.path, k_channelEnd))
            {
                const std::string path(part.begin(), part.end());
                std::error_code error;

                if(!path.empty() && !std::filesystem::exists(m_assets / core::fromUtf8(path), error) && !error)
                    return true;
            }

            return false;
        });
    }

    void TextureCache::writeKey(BinaryWriter& writer, const TextureCacheKey& key)
    {
        writer.writeText(key.path);
        writer.write(key.source);
        writer.write(static_cast<uint8_t>(key.settings.kind));
        writer.write(key.settings.alphaCutoff);
        writer.write(getSwitches(key.settings));
        writer.write(static_cast<uint32_t>(key.format));
    }

    TextureCacheKey TextureCache::readKey(BinaryReader& reader)
    {
        TextureCacheKey key;
        key.path = reader.readText();
        key.source = reader.read<FileStamp>();
        key.settings.kind = static_cast<TextureKind>(reader.read<uint8_t>());
        key.settings.alphaCutoff = reader.read<float>();

        const uint8_t switches = reader.read<uint8_t>();
        key.settings.compressed = (switches & k_compressed) != 0;
        key.settings.flipGreen = (switches & k_flipGreen) != 0;
        key.format = static_cast<gpu::Format>(reader.read<uint32_t>());
        return key;
    }

    bool TextureCache::readHeader(BinaryReader& reader, const TextureCacheKey& key, TextureData& out)
    {
        if(reader.read<uint32_t>() != k_magic || reader.read<uint32_t>() != k_formatVersion)
            return false;

        if(readKey(reader) != key)
            return false;

        out.format = key.format;
        out.width = reader.read<uint32_t>();
        out.height = reader.read<uint32_t>();
        out.mipmaps = TextureCompressor::getMipmaps(out.format, out.width, out.height);
        return true;
    }

    std::filesystem::path TextureCache::getFile(const TextureCacheKey& key) const
    {
        const uint8_t kind = static_cast<uint8_t>(key.settings.kind);
        const uint8_t switches = getSwitches(key.settings);

        uint64_t name = addToChecksum(0, key.path.data(), key.path.size());
        name = addToChecksum(name, &kind, sizeof(kind));
        name = addToChecksum(name, &key.settings.alphaCutoff, sizeof(key.settings.alphaCutoff));
        name = addToChecksum(name, &switches, sizeof(switches));

        return m_directory / std::format("{:016x}{}", name, k_extension);
    }

    uint8_t TextureCache::getSwitches(const TextureImport& settings)
    {
        return static_cast<uint8_t>((settings.compressed ? k_compressed : 0) | (settings.flipGreen ? k_flipGreen : 0));
    }
} //namespace vlx::engine::assets
