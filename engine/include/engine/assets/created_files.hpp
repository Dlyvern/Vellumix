#ifndef VLX_ENGINE_ASSETS_CREATED_FILES_HPP
#define VLX_ENGINE_ASSETS_CREATED_FILES_HPP

#include <cstddef>
#include <filesystem>
#include <span>
#include <vector>

namespace vlx::engine::assets
{
    class CreatedFiles
    {
    public:
        CreatedFiles() = default;
        ~CreatedFiles();
        CreatedFiles(const CreatedFiles&) = delete;
        CreatedFiles& operator=(const CreatedFiles&) = delete;

        void add(const std::filesystem::path& file);
        bool createFolder(const std::filesystem::path& folder);
        bool copyFile(const std::filesystem::path& from, const std::filesystem::path& to);
        bool writeFile(std::span<const std::byte> bytes, const std::filesystem::path& to);

        void keep();
        void remove();

    private:
        std::vector<std::filesystem::path> m_paths;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_CREATED_FILES_HPP
