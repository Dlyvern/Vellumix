#include "project_item.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/image.hpp"

#include <filesystem>
#include <system_error>

namespace vlx::folio
{
    ProjectItem::ProjectItem(const ProjectEntry& entry) : m_entry(entry)
    {
        constexpr float k_height = 44.0f;
        constexpr float k_iconSize = 28.0f;

        m_entry.file = m_entry.file.lexically_normal();

        setSize({0.0f, k_height});
        setLayout({.direction = ui::Direction::Row, .gap = 10.0f, .padding = {8.0f, 0.0f}, .align = ui::Align::Center});
        setTooltip(core::toUtf8(m_entry.file));

        auto& icon = add<ui::Image>();
        icon.setSize({k_iconSize, k_iconSize});
        icon.setPlaceholder(m_entry.name);
        icon.setIgnoresMouse(true);

        auto& text = add<ui::Widget>();
        text.setLayout({.direction = ui::Direction::Column});
        text.setStretch(1.0f);
        text.setIgnoresMouse(true);
        text.add<ui::Label>(m_entry.name).setElide(ui::Elide::End);

        m_note = &text.add<ui::Label>("");
        m_note->setVisible(false);

        checkFile();
    }

    void ProjectItem::checkFile()
    {
        std::error_code error;
        m_found = std::filesystem::exists(m_entry.file, error);
    }

    void ProjectItem::update(const project::Project* running)
    {
        if(running && running->file.lexically_normal() == m_entry.file)
            setState(ProjectState::Running);
        else
            setState(m_found ? ProjectState::Ready : ProjectState::Missing);
    }

    void ProjectItem::setSelected(bool selected)
    {
        if(selected == m_selected)
            return;

        m_selected = selected;
        requestRedraw();
    }

    const ProjectEntry& ProjectItem::getEntry() const
    {
        return m_entry;
    }

    ProjectState ProjectItem::getState() const
    {
        return m_state;
    }

    bool ProjectItem::isFound() const
    {
        return m_found;
    }

    void ProjectItem::onDraw(ui::Canvas& canvas)
    {
        const ui::Theme& theme = getTheme();

        if(m_selected || m_hovered)
            canvas.drawRect({}, getSize(), m_selected ? theme.frame : theme.popup, theme.radius);

        ui::Color border = m_hovered ? theme.borderHovered : theme.border;

        if(m_selected)
            border = theme.accent;

        canvas.drawBorder({}, getSize(), border, 1.0f, theme.radius);
    }

    void ProjectItem::onMouseEnter()
    {
        m_hovered = true;
        requestRedraw();
    }

    void ProjectItem::onMouseLeave()
    {
        m_hovered = false;
        requestRedraw();
    }

    void ProjectItem::onMousePress(math::Vec2 position)
    {
        if(onSelected)
            onSelected();
    }

    void ProjectItem::onDoubleClick(math::Vec2 position)
    {
        if(onActivated)
            onActivated();
    }

    bool ProjectItem::onRightClick(math::Vec2 position)
    {
        if(onMenuWanted)
            onMenuWanted(getRootPosition() + position);

        return true;
    }

    void ProjectItem::setState(ProjectState state)
    {
        if(state == m_state)
            return;

        m_state = state;
        m_note->setText(state == ProjectState::Running ? "Running" : "Not found");
        m_note->setStyle(state == ProjectState::Running ? ui::TextStyle::Accent : ui::TextStyle::Warning);
        m_note->setVisible(state != ProjectState::Ready);
    }
} //namespace vlx::folio
