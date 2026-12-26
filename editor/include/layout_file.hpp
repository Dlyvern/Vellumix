#ifndef VLX_EDITOR_LAYOUT_FILE_HPP
#define VLX_EDITOR_LAYOUT_FILE_HPP

#include <filesystem>
#include <string>
#include <string_view>

namespace vlx::editor
{
    class LayoutFile
    {
    public:
        explicit LayoutFile(std::filesystem::path path);

        std::string load() const;
        void save(std::string_view text) const;

    private:
        std::filesystem::path m_path;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_LAYOUT_FILE_HPP
