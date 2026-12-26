#include "notice_bar.hpp"

#include "icons.hpp"

#include "vellumix/ui/canvas.hpp"

#include <utility>

namespace vlx::folio
{
    NoticeBar::NoticeBar()
    {
        setLayout({.direction = ui::Direction::Row, .gap = 12.0f, .padding = {16.0f, 10.0f}, .align = ui::Align::Center});
        setVisible(false);

        auto& text = add<ui::Widget>();
        text.setLayout({.direction = ui::Direction::Column, .gap = 2.0f});
        text.setStretch(1.0f);

        m_title = &text.add<ui::Label>("");
        m_title->setStyle(ui::TextStyle::Warning);
        m_title->setElide(ui::Elide::End);

        m_text = &text.add<ui::Label>("");
        m_text->setElide(ui::Elide::End);

        m_button = &add<ui::Button>("");
        m_button->setStyle(ui::ButtonStyle::Accent);
        m_button->onClicked = [this]
        {
            if(onAccepted)
                onAccepted();
        };

        auto& close = add<ui::Button>("");
        close.setIcon(icons::drawCross);
        close.setTooltip("Hide this message");
        close.onClicked = [this]
        {
            if(onClosed)
                onClosed();
        };
    }

    void NoticeBar::show(std::string title, std::string text, std::string button)
    {
        m_text->setVisible(!text.empty());
        m_button->setVisible(!button.empty());

        m_title->setText(std::move(title));
        m_text->setText(std::move(text));
        m_button->setText(std::move(button));
        setVisible(true);
    }

    void NoticeBar::onDraw(ui::Canvas& canvas)
    {
        const ui::Theme& theme = getTheme();
        canvas.drawRect({}, getSize(), theme.popup, theme.radius);
        canvas.drawBorder({}, getSize(), theme.warning, 1.0f, theme.radius);
    }
} //namespace vlx::folio
