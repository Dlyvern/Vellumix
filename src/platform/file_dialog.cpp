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
} //namespace vlx::platform
