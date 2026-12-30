#include "script_errors_tab.hpp"

#include "vellumix/ui/label.hpp"
#include "vellumix/ui/scroll_area.hpp"

#include <algorithm>

namespace vlx::editor
{
    ScriptErrorsTab::ScriptErrorsTab(ui::DockArea& dock, ui::DockPanel& neighbour) : m_dock(dock), m_neighbour(neighbour)
    {

    }

    void ScriptErrorsTab::show(const std::vector<BuildError>& errors)
    {
        constexpr float k_gap = 6.0f;
        constexpr float k_padding = 12.0f;

        if(!m_panel)
            addPanel();

        if(m_content)
            m_content->deleteLater();

        m_content = &m_panel->getContent().add<ui::Widget>();
        m_content->setLayout({ui::Direction::Column, k_gap, math::Vec2(k_padding, k_gap)});
        m_content->setStretch(1.0f);

        auto& hint = m_content->add<ui::Label>("Fix these errors and come back to the editor, it builds again by itself.");
        hint.setStyle(ui::TextStyle::Dim);
        hint.setElide(ui::Elide::End);

        auto& area = m_content->add<ui::ScrollArea>();
        area.setStretch(1.0f);

        ui::Widget& list = area.getContent();
        list.setLayout({ui::Direction::Column, k_gap});

        for(const BuildError& error : errors)
            addError(list, error);

        m_panel->open();
    }

    void ScriptErrorsTab::close()
    {
        if(!m_panel)
            return;

        m_panel->close();
        m_panel->deleteLater();
        m_panel = nullptr;
        m_content = nullptr;
    }

    void ScriptErrorsTab::addPanel()
    {
        m_panel = &m_dock.addPanel("Script Errors", ui::DockSide::Center, m_neighbour);
        m_panel->setTemporary(true);
        m_panel->onClosed = [this] { close(); };
    }

    void ScriptErrorsTab::addError(ui::Widget& list, const BuildError& error) const
    {
        constexpr float k_gap = 12.0f;
        constexpr float k_placeWidth = 220.0f;

        const std::string tooltip = breakLines(error.text);

        auto& row = list.add<ui::Widget>();
        row.setLayout({ui::Direction::Row, k_gap});

        if(!error.file.empty())
        {
            auto& place = row.add<ui::Label>(error.getPlace());
            place.setStyle(ui::TextStyle::Accent);
            place.setElide(ui::Elide::Start);
            place.setSize({k_placeWidth, 0.0f});
            place.setTooltip(error.getPlace());
        }

        auto& text = row.add<ui::Label>(error.text);
        text.setElide(ui::Elide::End);
        text.setStretch(1.0f);
        text.setTooltip(tooltip);
    }

    std::string ScriptErrorsTab::breakLines(std::string_view text)
    {
        constexpr size_t k_lineLength = 100;

        std::string lines;

        while(text.size() > k_lineLength)
        {
            const size_t space = text.rfind(' ', k_lineLength);

            if(space == std::string_view::npos || space == 0)
                break;

            lines.append(text.substr(0, space)).append("\n");
            text.remove_prefix(space + 1);
        }

        return lines.append(text);
    }
} //namespace vlx::editor
