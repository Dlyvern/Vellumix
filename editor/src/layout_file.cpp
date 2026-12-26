#include "layout_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    LayoutFile::LayoutFile(std::filesystem::path path) : m_path(std::move(path))
    {

    }

    std::string LayoutFile::load() const
    {
        if(m_path.empty())
            return {};

        std::ifstream stream(m_path, std::ios::binary);
        return {std::istreambuf_iterator<char>(stream), {}};
    }

    void LayoutFile::save(std::string_view text) const
    {
        if(m_path.empty())
            return;

        std::error_code error;
        std::filesystem::create_directories(m_path.parent_path(), error);

        std::filesystem::path temporary = m_path;
        temporary += ".tmp";

        std::ofstream stream(temporary, std::ios::binary);
        stream << text;
        stream.close();

        if(stream)
            std::filesystem::rename(temporary, m_path, error);

        if(!stream || error)
            VLX_WARN("The panel layout could not be saved to {}", core::toUtf8(m_path));
    }
} //namespace vlx::editor
