#ifndef VLX_ENGINE_ASSETS_SHADER_CACHE_HPP
#define VLX_ENGINE_ASSETS_SHADER_CACHE_HPP

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace vlx::engine::assets
{
    class ShaderCache
    {
    public:
        explicit ShaderCache(const std::filesystem::path& cacheDirectory);

        std::optional<std::vector<uint32_t>> load(std::string_view setup, std::string_view pass, uint64_t content) const;
        bool save(std::string_view setup, std::string_view pass, uint64_t content, const std::vector<uint32_t>& code) const;
        size_t removeOutdated() const;

        static uint64_t addToContent(uint64_t content, std::string_view text);

    private:
        std::filesystem::path getFile(std::string_view setup, std::string_view pass) const;

        std::filesystem::path m_directory;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_SHADER_CACHE_HPP
