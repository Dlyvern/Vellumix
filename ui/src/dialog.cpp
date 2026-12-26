#include "vellumix/ui/dialog.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/panel.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_padding = 20.0f;
        constexpr float k_gap = 10.0f;
        constexpr float k_sectionGap = 20.0f;
        constexpr float k_buttonHeight = 32.0f;
        constexpr float k_minButtonWidth = 90.0f;

        std::string wrap(const Font& font, std::string_view text, float width)
        {
            std::string result;
            std::string line;

            while(!text.empty())
            {
                const size_t end = text.find_first_of(" \n");
                const std::string_view word = text.substr(0, end);
                const char separator = end == std::string_view::npos ? '\0' : text[end];
                text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);

                if(!line.empty() && font.measure(line + std::string(word)).x > width)
                {
                    result += line + '\n';
                    line.clear();
                }

                line += word;

                if(separator == '\n')
                {
                    result += line + '\n';
                    line.clear();
                }
                else if(separator == ' ')
                {
                    line += ' ';
                }
            }

            return result + line;
        }
    } //namespace

    Dialog::Dialog(std::string title)
    {
        m_panel = &add<Panel>();
        m_title = &m_panel->add<Label>(std::move(title));
        m_label = &m_panel->add<Label>("");
        m_label->setStyle(TextStyle::Dim);
        m_content = &m_panel->add<Widget>();
        setFloating(true);
        setVisible(false);
    }

    void Dialog::setTitle(std::string title)
    {
        m_title->setText(std::move(title));
    }

    void Dialog::setText(std::string text)
    {
        m_text = std::move(text);
        arrange();
    }

    void Dialog::setTitleFont(const Font& font)
    {
        m_title->setFont(font);
        arrange();
    }

    void Dialog::setWidth(float width)
    {
        m_width = width;
        arrange();
    }

    void Dialog::setContentHeight(float height)
    {
        m_contentHeight = height;
        arrange();
    }

    Widget& Dialog::getContent()
    {
        return *m_content;
    }

    Button& Dialog::addButton(std::string text)
    {
        Button& button = m_panel->add<Button>(std::move(text));
        m_buttons.push_back(&button);
        arrange();
        return button;
    }

    void Dialog::open()
    {
        setVisible(true);
        raise();
        arrange();
        requestFocus();
    }

    void Dialog::close()
    {
        setVisible(false);
    }

    bool Dialog::isOpen() const
    {
        return isVisible();
    }

    void Dialog::onLayout()
    {
        arrange();
    }

    void Dialog::onDraw(Canvas& canvas)
    {
        canvas.drawRect({}, getSize(), getTheme().shade);
    }

    bool Dialog::onScroll(float delta)
    {
        return true;
    }

    bool Dialog::onRightClick(math::Vec2 position)
    {
        return true;
    }

    bool Dialog::trapsFocus() const
    {
        return true;
    }

    bool Dialog::acceptsFocus() const
    {
        return true;
    }

    bool Dialog::onKeyPress(const KeyEvent& event)
    {
        if(event.key == platform::Key::Escape && !event.repeated)
        {
            close();

            if(onCancelled)
                onCancelled();
        }

        return event.key != platform::Key::Tab;
    }

    void Dialog::arrange()
    {
        const Font* font = getFont();

        if(!isOpen() || !getParent() || !font)
            return;

        const math::Vec2 area = getParent()->getSize();
        setPosition({});
        setSize(area);

        const float innerWidth = m_width - k_padding * 2.0f;
        float y = k_padding;

        m_title->setPosition({k_padding, y});
        y += m_title->getFont()->getLineHeight();

        m_label->setText(wrap(*font, m_text, innerWidth));

        if(!m_text.empty())
        {
            y += k_gap;
            m_label->setPosition({k_padding, y});
            y += font->measure(m_label->getText()).y;
        }

        m_content->setPosition({k_padding, y + k_gap});
        m_content->setSize({innerWidth, m_contentHeight});

        if(m_contentHeight > 0.0f)
            y += k_gap + m_contentHeight;

        if(!m_buttons.empty())
        {
            y += k_sectionGap;
            float right = m_width - k_padding;

            for(auto button = m_buttons.rbegin(); button != m_buttons.rend(); ++button)
            {
                const float textWidth = font->measure((*button)->getText()).x;
                const float width = std::max(std::ceil(textWidth) + k_padding * 2.0f, k_minButtonWidth);

                (*button)->setSize({width, k_buttonHeight});
                (*button)->setPosition({right - width, y});
                right -= width + k_gap;
            }

            y += k_buttonHeight;
        }

        const math::Vec2 size(m_width, std::ceil(y + k_padding));
        m_panel->setSize(size);
        m_panel->setPosition(glm::floor(glm::max((area - size) * 0.5f, math::Vec2(0.0f))));
    }
} //namespace vlx::ui
