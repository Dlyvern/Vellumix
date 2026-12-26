#include "vellumix/ui/section.hpp"

#include "icons.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_headerHeight = 30.0f;
        constexpr float k_actionsMargin = 4.0f;
        constexpr float k_actionsGap = 4.0f;
        constexpr float k_arrowSpace = 28.0f;
        constexpr float k_iconSize = 14.0f;
        constexpr float k_iconGap = 8.0f;
        constexpr float k_contentGap = 8.0f;
        constexpr math::Vec2 k_contentPadding(12.0f, 10.0f);
    } //namespace

    class Section::Header : public Widget
    {
    public:
        explicit Header(Section& section) : m_section(section)
        {

        }

    protected:
        math::Vec2 measure() const override
        {
            const Font* font = getFont();
            const math::Vec2 actions = m_section.m_actions->getPreferredSize();
            const float title = font ? font->measure(m_section.m_title).x : 0.0f;

            return {getTitleLeft() + title + k_actionsMargin * 2.0f + actions.x, std::max(k_headerHeight, actions.y + k_actionsMargin * 2.0f)};
        }

        void onLayout() override
        {
            const math::Vec2 actions = m_section.m_actions->getPreferredSize();
            place(*m_section.m_actions, {getSize().x - actions.x - k_actionsMargin, std::floor((getSize().y - actions.y) * 0.5f)}, actions);
        }

        void onDraw(Canvas& canvas) override
        {
            const Theme& theme = getTheme();
            const math::Vec2 size = getSize();
            const float center = size.y * 0.5f;
            const Color text = isEnabled() ? theme.text : theme.textDim;

            canvas.drawRect({}, size, m_hovered ? theme.frameHovered : theme.frame, theme.radius);

            if(m_focused)
                canvas.drawBorder({}, size, theme.accent, 1.0f, theme.radius);

            if(m_section.m_open)
                drawArrowDown(canvas, {k_arrowSpace * 0.5f, center}, text);
            else
                drawArrowRight(canvas, {k_arrowSpace * 0.5f, center}, text);

            if(m_section.m_icon)
                m_section.m_icon(canvas, {k_arrowSpace + k_iconSize * 0.5f, center}, k_iconSize, theme.textDim);

            if(const Font* font = getFont())
            {
                const float left = getTitleLeft();
                const float right = m_section.m_actions->getPosition().x - k_actionsMargin;

                canvas.pushClip({left, 0.0f}, {std::max(right - left, 0.0f), size.y});
                canvas.drawText(*font, {left, (size.y - font->getLineHeight()) * 0.5f}, m_section.m_title, text);
                canvas.popClip();
            }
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
            if(inside)
                m_section.toggle();
        }

        bool acceptsFocus() const override
        {
            return true;
        }

        void onFocusGained() override
        {
            m_focused = true;
            requestRedraw();
        }

        void onFocusLost() override
        {
            m_focused = false;
            requestRedraw();
        }

        bool onKeyPress(const KeyEvent& event) override
        {
            using platform::Key;

            if(event.key != Key::Space && event.key != Key::Enter && event.key != Key::NumpadEnter)
                return false;

            if(!event.repeated)
                m_section.toggle();

            return true;
        }

    private:
        float getTitleLeft() const
        {
            return m_section.m_icon ? k_arrowSpace + k_iconSize + k_iconGap : k_arrowSpace;
        }

        Section& m_section;
        bool m_hovered{false};
        bool m_focused{false};
    };

    Section::Section(std::string title) : m_title(std::move(title))
    {
        setLayout({Direction::Column});

        m_header = &add<Header>(*this);
        m_actions = &m_header->add<Widget>();
        m_actions->setLayout({Direction::Row, k_actionsGap, {}, Align::Center});

        m_content = &add<Widget>();
        m_content->setLayout({Direction::Column, k_contentGap, k_contentPadding});
    }

    void Section::setTitle(std::string title)
    {
        if(title == m_title)
            return;

        m_title = std::move(title);
        m_header->requestLayout();
    }

    void Section::setIcon(IconFunction icon)
    {
        if(icon == m_icon)
            return;

        m_icon = icon;
        m_header->requestLayout();
    }

    void Section::setOpen(bool open)
    {
        if(open == m_open)
            return;

        m_open = open;
        m_content->setVisible(open);
    }

    Widget& Section::getActions()
    {
        return *m_actions;
    }

    Widget& Section::getContent()
    {
        return *m_content;
    }

    const std::string& Section::getTitle() const
    {
        return m_title;
    }

    IconFunction Section::getIcon() const
    {
        return m_icon;
    }

    bool Section::isOpen() const
    {
        return m_open;
    }

    void Section::toggle()
    {
        setOpen(!m_open);

        if(onToggled)
            onToggled(m_open);
    }
} //namespace vlx::ui
