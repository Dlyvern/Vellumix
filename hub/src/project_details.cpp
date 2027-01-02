#include "project_details.hpp"

#include "icons.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/platform/clipboard.hpp"
#include "vellumix/platform/open_folder.hpp"
#include "vellumix/ui/canvas.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <utility>

namespace vlx::folio
{
    namespace
    {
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

    class ProjectDetails::Fade : public ui::Widget
    {
    protected:
        void onDraw(ui::Canvas& canvas) override
        {
            constexpr float k_border = 1.0f;
            constexpr float k_height = 180.0f;
            constexpr uint8_t k_middleAlpha = 200;
            constexpr uint8_t k_bottomAlpha = 240;

            const ui::Theme& theme = getTheme();
            const math::Vec2 size = getSize();
            const float half = k_height * 0.5f;

            ui::Color top = theme.shade;
            ui::Color middle = theme.shade;
            ui::Color bottom = theme.shade;
            top.a = 0;
            middle.a = k_middleAlpha;
            bottom.a = k_bottomAlpha;

            canvas.drawGradient({k_border, size.y - k_height}, {size.x - k_border * 2.0f, half}, top, middle, ui::Direction::Column);
            canvas.drawGradient({k_border, size.y - half}, {size.x - k_border * 2.0f, half - k_border}, middle, bottom, ui::Direction::Column);
            canvas.drawBorder({}, size, theme.border, k_border, theme.radius);
        }
    };

    ProjectDetails::ProjectDetails(const ui::Font& titleFont) : m_titleFont(titleFont)
    {
        constexpr float k_openWidth = 110.0f;

        setLayout({.direction = ui::Direction::Column, .padding = {20.0f, 18.0f}});

        m_picture = &add<ui::Image>();
        m_picture->setFloating(true);

        m_fade = &add<Fade>();
        m_fade->setFloating(true);

        add<ui::Widget>().setStretch(1.0f);

        auto& row = add<ui::Widget>();
        row.setLayout({.direction = ui::Direction::Row, .gap = 16.0f, .align = ui::Align::End});

        auto& text = row.add<ui::Widget>();
        text.setLayout({.direction = ui::Direction::Column, .gap = 4.0f});
        text.setStretch(1.0f);

        m_name = &text.add<ui::Label>("");
        m_name->setFont(titleFont);
        m_name->setElide(ui::Elide::End);

        m_path = &text.add<ui::Label>("");

        m_info = &text.add<ui::Label>("");
        m_info->setElide(ui::Elide::End);

        auto& buttons = row.add<ui::Widget>();
        buttons.setLayout({.direction = ui::Direction::Row, .gap = 8.0f});

        m_more = &buttons.add<ui::Button>("");
        m_more->setIcon(icons::drawMore);
        m_more->setTooltip("More");
        addMenu(*m_more);

        m_open = &buttons.add<ui::Button>("Open");
        m_open->setSize({k_openWidth, 0.0f});
        m_open->onClicked = [this]
        {
            if(onOpen)
                onOpen();
        };
    }

    void ProjectDetails::show(const ProjectItem& item)
    {
        m_entry = item.getEntry();
        m_engineVersion.clear();

        project::Project project;

        if(item.isFound() && project::loadProject(m_entry.file, project))
            m_engineVersion = std::move(project.engineVersion);

        m_name->setText(m_entry.name);
        m_picture->setPlaceholder(m_entry.name);
        showLetter();
    }

    void ProjectDetails::update(ProjectState state, const project::Project* running)
    {
        std::string path = getFolder();
        std::string info = getInfo();

        if(state == ProjectState::Missing)
            path = "Not found: " + path;
        else if(state == ProjectState::Running)
            info = "Open in the editor. Close the editor to open another project.";
        else if(running)
            info = std::format("\"{}\" is open. Close the editor first.", running->name);

        m_path->setText(std::move(path));
        m_path->setStyle(state == ProjectState::Missing ? ui::TextStyle::Warning : ui::TextStyle::Normal);
        m_path->setElide(state == ProjectState::Missing ? ui::Elide::End : ui::Elide::Start);
        m_info->setText(std::move(info));

        m_open->setText(state == ProjectState::Running ? "Running" : "Open");
        m_open->setEnabled(state == ProjectState::Ready && !running);
        m_showInFolder->setEnabled(state != ProjectState::Missing);
    }

    void ProjectDetails::setOpenStyle(ui::ButtonStyle style)
    {
        m_open->setStyle(style);
    }

    void ProjectDetails::openMenuAt(math::Vec2 rootPosition)
    {
        m_menu->openAt(rootPosition - m_more->getRootPosition());
    }

    void ProjectDetails::onLayout()
    {
        Widget::onLayout();
        place(*m_picture, {}, getSize());
        place(*m_fade, {}, getSize());
    }

    void ProjectDetails::showLetter()
    {
        constexpr float k_letterSize = 160.0f;

        const std::string letter = m_picture->getPlaceholderLetter();
        const auto [entry, added] = m_letterFonts.try_emplace(letter);

        if(added)
            entry->second = ui::Font::load(ui::Font::getDefaultPath(), k_letterSize, m_titleFont.getScale(), letter);

        m_picture->setFont(entry->second ? *entry->second : m_titleFont);
    }

    void ProjectDetails::addMenu(ui::Button& button)
    {
        m_menu = &button.add<ui::Menu>();
        m_showInFolder = &m_menu->addItem("Show in folder");
        m_showInFolder->onClicked = [this]
        {
            platform::showInFolder(m_entry.file);
        };

        m_menu->addItem("Copy path").onClicked = [this]
        {
            platform::setClipboardText(getFolder());
        };

        m_menu->addSeparator();

        auto& remove = m_menu->addItem("Remove from list", "Del");
        remove.setTooltip("Folio forgets this project, its files stay on disk");
        remove.onClicked = [this]
        {
            if(onRemove)
                onRemove();
        };

        button.onClicked = [this]
        {
            m_menu->openBelow();
        };
    }

    std::string ProjectDetails::getFolder() const
    {
        std::filesystem::path folder = m_entry.file.parent_path();
        return core::toUtf8(folder.make_preferred());
    }

    std::string ProjectDetails::getInfo() const
    {
        std::string info = m_entry.lastOpened == 0 ? "Not opened yet" : "Last opened: " + getTimeText(m_entry.lastOpened);

        if(!m_engineVersion.empty())
            info += " \xC2\xB7 Engine " + m_engineVersion;

        return info;
    }
} //namespace vlx::folio
