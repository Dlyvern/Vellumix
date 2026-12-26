#include "assets/texture_cache.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <format>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr uint32_t k_magic = 0x54584C56;
        constexpr uint32_t k_formatVersion = 1;
        constexpr std::string_view k_folder = "textures";
        constexpr std::string_view k_extension = ".vlxtexture";
    } //namespace

    TextureCache::TextureCache(const std::filesystem::path& cacheDirectory, const std::filesystem::path& assetsDirectory) : m_directory(cacheDirectory / k_folder), m_assets(assetsDirectory)
    {

    }

    std::optional<TextureCacheKey> TextureCache::makeKey(const std::filesystem::path& source, const TextureImport& settings) const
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

        return TextureCacheKey{core::toUtf8(relative), *stamp, settings, TextureCompressor::getFormat(settings.kind)};
    }

    bool TextureCache::load(const TextureCacheKey& key, TextureData& out) const
    {
        const std::filesystem::path file = getFile(key);

        std::error_code error;

        if(!std::filesystem::exists(file, error))
            return false;

        BinaryReader reader(file);

        if(reader.read<uint32_t>() != k_magic || reader.read<uint32_t>() != k_formatVersion)
            return false;

        if(readKey(reader) != key)
            return false;

        TextureData texture;
        texture.format = key.format;
        texture.width = reader.read<uint32_t>();
        texture.height = reader.read<uint32_t>();
        texture.mipmaps = TextureCompressor::getMipmaps(texture.width, texture.height);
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

            std::error_code error;
            return !std::filesystem::exists(m_assets / core::fromUtf8(key.path), error) && !error;
        });
    }

    void TextureCache::writeKey(BinaryWriter& writer, const TextureCacheKey& key)
    {
        writer.writeText(key.path);
        writer.write(key.source);
        writer.write(static_cast<uint8_t>(key.settings.kind));
        writer.write(key.settings.alphaCutoff);
        writer.write(static_cast<uint32_t>(key.format));
    }

    TextureCacheKey TextureCache::readKey(BinaryReader& reader)
    {
        TextureCacheKey key;
        key.path = reader.readText();
        key.source = reader.read<FileStamp>();
        key.settings.kind = static_cast<TextureKind>(reader.read<uint8_t>());
        key.settings.alphaCutoff = reader.read<float>();
        key.format = static_cast<gpu::Format>(reader.read<uint32_t>());
        return key;
    }

    std::filesystem::path TextureCache::getFile(const TextureCacheKey& key) const
    {
        const uint8_t kind = static_cast<uint8_t>(key.settings.kind);

        uint64_t name = addToChecksum(0, key.path.data(), key.path.size());
        name = addToChecksum(name, &kind, sizeof(kind));
        name = addToChecksum(name, &key.settings.alphaCutoff, sizeof(key.settings.alphaCutoff));

        return m_directory / std::format("{:016x}{}", name, k_extension);
    }
} //namespace vlx::engine::assets
