#ifndef VLX_FOLIO_SETTINGS_DIALOG_HPP
#define VLX_FOLIO_SETTINGS_DIALOG_HPP

#include "settings.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/text_field.hpp"

#include <filesystem>
#include <functional>
#include <string>

namespace vlx::folio
{
    class SettingsDialog : public ui::Dialog
    {
    public:
        explicit SettingsDialog(const ui::Font& titleFont);

        void show(const Settings& settings);
        void setFolder(std::filesystem::path folder);

        std::function<void(const Settings&)> onSaved;
        std::function<void(const std::filesystem::path& startFolder)> onBrowse;

    private:
        ui::Widget& addRow(std::string label);
        Settings getSettings() const;
        void save();
        void showState();

        ui::TextField* m_folder{nullptr};
        ui::ComboBox* m_afterOpen{nullptr};
        ui::Label* m_note{nullptr};
        ui::Button* m_save{nullptr};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_SETTINGS_DIALOG_HPP
