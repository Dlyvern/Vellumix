#include "vellumix/platform/file_dialog.hpp"

#include <utility>

namespace vlx::platform
{
    FileDialog::FileDialog(std::string title) : m_title(std::move(title))
    {

    }

    void FileDialog::setFileType(std::string name, std::vector<std::string> extensions)
    {
        m_typeName = std::move(name);
        m_extensions = std::move(extensions);
    }

    std::optional<std::filesystem::path> FileDialog::open(const Window& owner) const
    {
        return show(owner, Target::File, {});
    }

    std::optional<std::filesystem::path> FileDialog::openFolder(const Window& owner, const std::filesystem::path& startFolder) const
    {
        return show(owner, Target::Folder, startFolder);
    }
} //namespace vlx::platform
