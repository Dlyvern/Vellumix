#ifndef VLX_ENGINE_ASSETS_TEXTURE_FINDER_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_FINDER_HPP

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::engine::assets
{
    class TextureFinder
    {
    public:
        explicit TextureFinder(const std::filesystem::path& model);

        std::filesystem::path find(std::string_view originalPath) const;

        static std::filesystem::path getMediaFolder(const std::filesystem::path& model);
        static std::vector<std::filesystem::path> chooseNames(std::span<const std::string> originalPaths);

    private:
        static std::vector<std::filesystem::path> getParts(std::string_view originalPath);
        static std::filesystem::path joinLast(std::span<const std::filesystem::path> parts, size_t count);
        static std::string toKey(const std::filesystem::path& name);

        std::vector<std::filesystem::path> m_folders;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_FINDER_HPP
