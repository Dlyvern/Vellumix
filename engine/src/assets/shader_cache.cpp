#include "engine/assets/shader_cache.hpp"

#include "assets/binary_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <chrono>
#include <format>
#include <span>
#include <system_error>

namespace vlx::engine::assets
{
    static constexpr uint32_t k_magic = 0x53584C56;
    static constexpr uint32_t k_formatVersion = 1;
    static constexpr std::string_view k_extension = ".vlxshader";

    ShaderCache::ShaderCache(const std::filesystem::path& cacheDirectory) : m_directory(cacheDirectory / "shaders")
    {

    }

    std::optional<std::vector<uint32_t>> ShaderCache::load(std::string_view setup, std::string_view pass, uint64_t content) const
    {
        const std::filesystem::path file = getFile(setup, pass);
        std::error_code error;

        if(!std::filesystem::exists(file, error))
            return std::nullopt;

        std::vector<uint32_t> code;

        {
            BinaryReader reader(file);

            if(reader.read<uint32_t>() != k_magic || reader.read<uint32_t>() != k_formatVersion || reader.readText() != setup || reader.readText() != pass || reader.read<uint64_t>() != content)
                return std::nullopt;

            code = reader.readArray<uint32_t>();

            if(!reader.finish() || code.empty())
            {
                VLX_WARN("A saved material shader is damaged, making it again: {}", core::toUtf8(file));
                return std::nullopt;
            }
        }

        std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now(), error);
        return code;
    }

    bool ShaderCache::save(std::string_view setup, std::string_view pass, uint64_t content, const std::vector<uint32_t>& code) const
    {
        const std::filesystem::path file = getFile(setup, pass);

        BinaryWriter writer(file);
        writer.write(k_magic);
        writer.write(k_formatVersion);
        writer.writeText(setup);
        writer.writeText(pass);
        writer.write(content);
        writer.writeArray(std::span<const uint32_t>(code));

        if(writer.finish())
            return true;

        VLX_WARN("Failed to save a material shader: {}", core::toUtf8(file));
        return false;
    }

    size_t ShaderCache::removeOutdated() const
    {
        return removeOutdatedFiles(m_directory, [](const std::filesystem::path& file)
        {
            constexpr std::chrono::days k_keptDays{30};

            if(file.extension() != k_extension)
                return false;

            BinaryReader reader(file);

            if(reader.read<uint32_t>() != k_magic || reader.read<uint32_t>() != k_formatVersion)
                return true;

            std::error_code error;
            const std::filesystem::file_time_type lastUse = std::filesystem::last_write_time(file, error);
            return !error && std::filesystem::file_time_type::clock::now() - lastUse > k_keptDays;
        });
    }

    uint64_t ShaderCache::addToContent(uint64_t content, std::string_view text)
    {
        const uint64_t size = text.size();
        return addToChecksum(addToChecksum(content, &size, sizeof(size)), text.data(), text.size());
    }

    std::filesystem::path ShaderCache::getFile(std::string_view setup, std::string_view pass) const
    {
        const uint64_t name = addToChecksum(addToChecksum(0, setup.data(), setup.size()), pass.data(), pass.size());
        return m_directory / std::format("{:016x}{}", name, k_extension);
    }
} //namespace vlx::engine::assets
