#include "project_row.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/image.hpp"

#include <chrono>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <string>
#include <system_error>

namespace vlx::folio
{
    namespace
    {
        constexpr float k_iconSize = 44.0f;
        constexpr float k_timeWidth = 130.0f;
        constexpr float k_buttonWidth = 90.0f;

        std::chrono::local_seconds toLocalTime(std::chrono::sys_seconds time)
        {
            try
            {
                return std::chrono::current_zone()->to_local(time);
            }
            catch(const std::runtime_error&)
            {
                return std::chrono::local_seconds(time.time_since_epoch());
            }
        }

        std::string getTimeText(int64_t lastOpened)
        {
            if(lastOpened == 0)
                return "Not opened yet";

            const auto opened = toLocalTime(std::chrono::sys_seconds(std::chrono::seconds(lastOpened)));
            const auto now = toLocalTime(std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
            const auto days = (std::chrono::floor<std::chrono::days>(now) - std::chrono::floor<std::chrono::days>(opened)).count();

            if(days <= 0)
                return std::format("Today, {:%H:%M}", opened);

            if(days == 1)
                return "Yesterday";

            if(days < 14)
                return std::format("{} days ago", days);

            if(days < 60)
                return std::format("{} weeks ago", days / 7);

            if(days < 730)
                return std::format("{} months ago", days / 30);

            return std::format("{} years ago", days / 365);
        }
    } //namespace

    ProjectRow::ProjectRow(const ProjectEntry& entry, const ui::Font& iconFont) : m_lastOpened(entry.lastOpened)
    {
        std::filesystem::path file = entry.file;
        file.make_preferred();

        std::error_code error;
        const bool exists = std::filesystem::exists(file, error);

        setLayout({.direction = ui::Direction::Row, .gap = 12.0f, .padding = {8.0f, 8.0f}, .align = ui::Align::Center});
        setTooltip(core::toUtf8(file));

        auto& icon = add<ui::Image>();
        icon.setSize({k_iconSize, k_iconSize});
        icon.setPlaceholder(entry.name);
        icon.setFont(iconFont);

        auto& text = add<ui::Widget>();
        text.setLayout({.direction = ui::Direction::Column, .gap = 4.0f});
        text.setStretch(1.0f);

        auto& name = text.add<ui::Label>(entry.name);
        name.setElide(ui::Elide::End);

        auto& path = text.add<ui::Label>(exists ? core::toUtf8(file.parent_path()) : "File not found: " + core::toUtf8(file));
        path.setElide(exists ? ui::Elide::Start : ui::Elide::End);
        path.setStyle(exists ? ui::TextStyle::Dim : ui::TextStyle::Warning);

        m_time = &add<ui::Label>("");
        m_time->setSize({k_timeWidth, 0.0f});
        m_time->setStyle(ui::TextStyle::Dim);

        m_openButton = &add<ui::Button>("Open");
        m_openButton->setSize({k_buttonWidth, 0.0f});
        m_openButton->onClicked = [this]
        {
            if(onOpen)
                onOpen();
        };

        auto& removeButton = add<ui::Button>("Remove");
        removeButton.setSize({k_buttonWidth, 0.0f});
        removeButton.setTooltip("Take this project off the list, its files stay on disk");
        removeButton.onClicked = [this]
        {
            if(onRemove)
                onRemove();
        };
    }

    void ProjectRow::update(bool canOpen)
    {
        m_time->setText(getTimeText(m_lastOpened));
        m_openButton->setEnabled(canOpen);
    }
} //namespace vlx::folio
