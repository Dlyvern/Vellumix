#include "setting_row.hpp"

#include "icons.hpp"

#include "vellumix/core/text.hpp"
#include "vellumix/ui/canvas.hpp"

#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_textWidth = 390.0f;
        constexpr float k_controlWidth = 260.0f;
        constexpr float k_controlHeight = 32.0f;
        constexpr float k_resetSize = 28.0f;
        constexpr float k_gap = 12.0f;
        constexpr float k_textGap = 4.0f;
        constexpr float k_dotSize = 6.0f;
        constexpr math::Vec2 k_padding{14.0f, 10.0f};
    } //namespace

    SettingRow::SettingRow(std::string name, std::string description, std::string pageName, const ui::Font& font) : m_font(font), m_searchText(core::toLower(name + " " + description))
    {
        setLayout({ui::Direction::Row, k_gap, k_padding, ui::Align::Start});

        auto& text = add<ui::Widget>();
        text.setLayout({ui::Direction::Column, k_textGap});
        text.setStretch(1.0f);

        auto& title = text.add<ui::Widget>();
        title.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});
        title.add<ui::Label>(std::move(name));

        m_page = &title.add<ui::Label>(std::move(pageName));
        m_page->setStyle(ui::TextStyle::Dim);
        m_page->setVisible(false);

        if(!description.empty())
            text.add<ui::Label>(m_font.wrap(description, k_textWidth)).setStyle(ui::TextStyle::Dim);

        m_obstacle = &text.add<ui::Label>("");
        m_obstacle->setStyle(ui::TextStyle::Accent);
        m_obstacle->setVisible(false);

        m_content = &add<ui::Widget>();
        m_content->setLayout({ui::Direction::Row, 0.0f, {}, ui::Align::Center});
        m_content->setSize({k_controlWidth, k_controlHeight});

        auto& resetArea = add<ui::Widget>();
        resetArea.setLayout({ui::Direction::Row, 0.0f, {}, ui::Align::Center});
        resetArea.setSize({k_resetSize, k_controlHeight});

        m_reset = &resetArea.add<ui::Button>("");
        m_reset->setIcon(icons::drawReset);
        m_reset->setSize(math::Vec2(k_resetSize));
        m_reset->setTooltip("Reset to default");
        m_reset->setVisible(false);
        m_reset->onClicked = [this] { reset(); };
    }

    SettingRow& SettingRow::setAdvanced()
    {
        m_advanced = true;
        return *this;
    }

    SettingRow& SettingRow::blockIf(std::function<std::string()> getObstacle)
    {
        m_getObstacle = std::move(getObstacle);
        return *this;
    }

    SettingRow& SettingRow::afterEdit(std::function<void()> action)
    {
        m_afterEdit = std::move(action);
        return *this;
    }

    void SettingRow::update()
    {
        if(onUpdate)
            onUpdate();

        if(const bool changed = isDifferent && isDifferent(); changed != m_changed)
        {
            m_changed = changed;
            m_reset->setVisible(changed);
            requestRedraw();
        }

        if(!m_getObstacle)
            return;

        if(std::string obstacle = m_getObstacle(); obstacle != m_obstacleText)
        {
            m_obstacleText = std::move(obstacle);
            m_obstacle->setText(m_font.wrap(m_obstacleText, k_textWidth));
            m_obstacle->setVisible(!m_obstacleText.empty());
            m_content->setEnabled(m_obstacleText.empty());
        }
    }

    void SettingRow::reportEdit()
    {
        if(m_afterEdit)
            m_afterEdit();

        if(onEdited)
            onEdited();
    }

    void SettingRow::reset()
    {
        if(!onReset)
            return;

        onReset();
        reportEdit();
    }

    void SettingRow::setPageShown(bool shown)
    {
        m_page->setVisible(shown);
    }

    ui::Widget& SettingRow::getContent()
    {
        return *m_content;
    }

    bool SettingRow::isAdvanced() const
    {
        return m_advanced;
    }

    bool SettingRow::isChanged() const
    {
        return m_changed;
    }

    bool SettingRow::matches(std::string_view lowerCaseWords) const
    {
        return m_searchText.find(lowerCaseWords) != std::string::npos;
    }

    void SettingRow::onDraw(ui::Canvas& canvas)
    {
        const ui::Theme& theme = getTheme();

        if(m_changed)
        {
            const math::Vec2 position((k_padding.x - k_dotSize) * 0.5f, k_padding.y + (m_font.getLineHeight() - k_dotSize) * 0.5f);
            canvas.drawRect(position, math::Vec2(k_dotSize), theme.accent, k_dotSize * 0.5f);
        }

        canvas.drawRect({0.0f, getSize().y - 1.0f}, {getSize().x, 1.0f}, theme.border);
    }
} //namespace vlx::editor
