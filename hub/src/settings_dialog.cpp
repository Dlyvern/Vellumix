#include "settings_dialog.hpp"

#include "new_project.hpp"

#include "vellumix/core/path.hpp"

#include <cstddef>
#include <filesystem>
#include <utility>

namespace vlx::folio
{
    SettingsDialog::SettingsDialog(const ui::Font& titleFont) : ui::Dialog("Settings")
    {
        constexpr float k_width = 600.0f;
        constexpr float k_contentHeight = 98.0f;
        constexpr float k_gap = 8.0f;

        setTitleFont(titleFont);
        setWidth(k_width);
        setContentHeight(k_contentHeight);
        getContent().setLayout({.direction = ui::Direction::Column, .gap = k_gap});

        auto& folderRow = addRow("Folder for new projects");
        m_folder = &folderRow.add<ui::TextField>();
        m_folder->setStretch(1.0f);
        m_folder->setPlaceholder("Next to your latest project");
        m_folder->onChanged = [this](const std::string&)
        {
            showState();
        };
        m_folder->onSubmitted = [this](const std::string&)
        {
            save();
        };

        auto& browse = folderRow.add<ui::Button>("Browse");
        browse.setTooltip("Choose the folder");
        browse.onClicked = [this]
        {
            if(onBrowse)
                onBrowse(core::fromUtf8(m_folder->getText()));
        };

        m_afterOpen = &addRow("When a project opens").add<ui::ComboBox>();
        m_afterOpen->setStretch(1.0f);
        m_afterOpen->setItems({"Keep Folio open", "Minimize Folio", "Close Folio"});
        m_afterOpen->onSelected = [this](size_t)
        {
            showState();
        };

        m_note = &getContent().add<ui::Label>("");
        m_note->setElide(ui::Elide::End);

        addButton("Cancel").onClicked = [this]
        {
            close();
        };

        m_save = &addButton("Save");
        m_save->onClicked = [this]
        {
            save();
        };
    }

    void SettingsDialog::show(const Settings& settings)
    {
        std::filesystem::path folder = settings.projectFolder;

        m_folder->setText(core::toUtf8(folder.make_preferred()));
        m_afterOpen->setSelected(static_cast<size_t>(settings.afterOpen));
        showState();
        open();
        m_folder->requestFocus();
    }

    void SettingsDialog::setFolder(std::filesystem::path folder)
    {
        m_folder->setText(core::toUtf8(folder.make_preferred()));
        showState();
        m_folder->requestFocus();
    }

    ui::Widget& SettingsDialog::addRow(std::string label)
    {
        constexpr float k_labelWidth = 170.0f;
        constexpr float k_gap = 8.0f;

        auto& row = getContent().add<ui::Widget>();
        row.setLayout({.direction = ui::Direction::Row, .gap = k_gap, .align = ui::Align::Center});
        row.add<ui::Label>(std::move(label)).setSize({k_labelWidth, 0.0f});
        return row;
    }

    Settings SettingsDialog::getSettings() const
    {
        return {core::fromUtf8(m_folder->getText()), static_cast<AfterOpen>(m_afterOpen->getSelected())};
    }

    void SettingsDialog::save()
    {
        showState();

        if(!m_save->isEnabled())
            return;

        close();

        if(onSaved)
            onSaved(getSettings());
    }

    void SettingsDialog::showState()
    {
        const Settings settings = getSettings();
        const bool valid = settings.projectFolder.empty() || NewProject::canUseFolder(settings.projectFolder);

        m_save->setEnabled(valid);
        m_note->setStyle(valid ? ui::TextStyle::Dim : ui::TextStyle::Warning);

        if(!valid)
        {
            m_note->setText("Type the full path of a folder, or leave the field empty");
            return;
        }

        switch(settings.afterOpen)
        {
            case AfterOpen::KeepOpen:
                m_note->setText("Folio stays as it is while the editor runs");
                break;

            case AfterOpen::Minimize:
                m_note->setText("Folio comes back when the editor stops with an error");
                break;

            case AfterOpen::Close:
                m_note->setText("The editor keeps running, but Folio cannot tell you about an error");
                break;
        }
    }
} //namespace vlx::folio
