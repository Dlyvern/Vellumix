#ifndef VLX_FOLIO_SETTINGS_HPP
#define VLX_FOLIO_SETTINGS_HPP

#include <filesystem>

namespace vlx::folio
{
    enum class AfterOpen
    {
        KeepOpen,
        Minimize,
        Close
    };

    struct Settings
    {
        std::filesystem::path projectFolder;
        AfterOpen afterOpen{AfterOpen::KeepOpen};
    };

    class SettingsFile
    {
    public:
        explicit SettingsFile(std::filesystem::path file);

        void load();
        bool change(const Settings& settings);

        const Settings& getSettings() const;

    private:
        std::filesystem::path m_file;
        Settings m_settings;
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_SETTINGS_HPP
