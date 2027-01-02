#ifndef VLX_PLATFORM_FILE_DIALOG_HPP
#define VLX_PLATFORM_FILE_DIALOG_HPP

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace vlx::platform
{
    class Window;

    class FileDialog
    {
    public:
        explicit FileDialog(std::string title);

        void setFileType(std::string name, std::vector<std::string> extensions);
        std::optional<std::filesystem::path> open(const Window& owner) const;
        std::optional<std::filesystem::path> openFolder(const Window& owner, const std::filesystem::path& startFolder = {}) const;

    private:
        enum class Target
        {
            File,
            Folder
        };

        std::optional<std::filesystem::path> show(const Window& owner, Target target, const std::filesystem::path& startFolder) const;

        std::string m_title;
        std::string m_typeName;
        std::vector<std::string> m_extensions;
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_FILE_DIALOG_HPP
