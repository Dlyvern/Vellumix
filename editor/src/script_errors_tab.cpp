#include "script_errors_tab.hpp"

#include "vellumix/platform/input.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/scroll_area.hpp"

#include <format>
#include <utility>

namespace vlx::editor
{
    class ScriptErrorsTab::Row : public ui::Widget
    {
    public:
        void setClickable(std::function<void()> onClicked)
        {
            m_onClicked = std::move(onClicked);
            setCursor(platform::CursorShape::Hand);
        }

    protected:
        void onDraw(ui::Canvas& canvas) override
        {
            const ui::Theme& theme = getTheme();

            if(m_hovered && m_onClicked)
                canvas.drawRect({}, getSize(), theme.frameHovered, theme.fieldRadius);
        }

        void onMouseEnter() override
        {
            m_hovered = true;
            requestRedraw();
        }

        void onMouseLeave() override
        {
            m_hovered = false;
            requestRedraw();
        }

        void onMouseRelease(bool inside) override
        {
            if(inside && m_onClicked)
                m_onClicked();
        }

    private:
        std::function<void()> m_onClicked;
        bool m_hovered{false};
    };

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
        list.setLayout({ui::Direction::Column});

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

        constexpr math::Vec2 k_padding{4.0f, 3.0f};

        auto& row = list.add<Row>();
        row.setLayout({ui::Direction::Row, k_gap, k_padding});
        row.setTooltip(breakLines(error.text));

        if(!error.file.empty())
        {
            auto& place = row.add<ui::Label>(error.getPlace());
            place.setStyle(ui::TextStyle::Accent);
            place.setElide(ui::Elide::Start);
            place.setSize({k_placeWidth, 0.0f});
            place.setIgnoresMouse(true);

            row.setTooltip(std::format("{}\n{}\n\nClick to open this line.", error.getPlace(), breakLines(error.text)));
            row.setClickable([this, error]
            {
                if(onErrorClicked)
                    onErrorClicked(error);
            });
        }

        auto& text = row.add<ui::Label>(error.text);
        text.setElide(ui::Elide::End);
        text.setStretch(1.0f);
        text.setIgnoresMouse(true);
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
