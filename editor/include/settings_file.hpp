#ifndef VLX_EDITOR_SETTINGS_FILE_HPP
#define VLX_EDITOR_SETTINGS_FILE_HPP

#include "editor_settings.hpp"

#include <filesystem>

namespace vlx::editor
{
    class SettingsFile
    {
    public:
        explicit SettingsFile(std::filesystem::path path);

        void load(EditorSettings& settings) const;
        void save(const EditorSettings& settings) const;

    private:
        std::filesystem::path m_path;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SETTINGS_FILE_HPP
