#include "vellumix/ui/title_bar.hpp"

#include "shorten.hpp"

#include "vellumix/platform/window.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/menu_bar.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace vlx::ui
{
    using platform::TitleBarPart;

    namespace
    {
        constexpr float k_minHeight = 32.0f;
        constexpr float k_buttonWidth = 46.0f;
        constexpr float k_iconSize = 10.0f;
        constexpr float k_titleGap = 12.0f;
        constexpr float k_minTitleWidth = 40.0f;
    } //namespace

    TitleBar::TitleBar(platform::Window& window) : m_window(window), m_menuBar(add<MenuBar>())
    {
        if(!m_window.hasCustomTitleBar())
            return;

        m_buttons.push_back(TitleBarPart::Minimize);

        if(m_window.isResizable())
            m_buttons.push_back(TitleBarPart::Maximize);

        m_buttons.push_back(TitleBarPart::Close);
        m_window.setTitleBar([this](math::Vec2 position) { return findPart(position); });
    }

    TitleBar::~TitleBar()
    {
        m_window.setTitleBar(nullptr);
    }

    MenuBar& TitleBar::getMenuBar()
    {
        return m_menuBar;
    }

    void TitleBar::setTitle(std::string title)
    {
        if(title == m_title)
            return;

        m_title = std::move(title);
        requestRedraw();
    }

    void TitleBar::update(float scale)
    {
        m_scale = scale;

        const State state{m_window.getHoveredTitleBarPart(), m_window.getPressedTitleBarPart(), m_window.isFocused(), m_window.isMaximized()};

        if(state == m_state)
            return;

        m_state = state;
        requestRedraw();
    }

    bool TitleBar::keepsFocus() const
    {
        return true;
    }

    math::Vec2 TitleBar::measure() const
    {
        const math::Vec2 menuSize = m_menuBar.getPreferredSize();
        return {menuSize.x + getButtonsWidth(), std::max(menuSize.y, k_minHeight)};
    }

    void TitleBar::onLayout()
    {
        const math::Vec2 size = getSize();
        const float space = std::max(size.x - getButtonsWidth(), 0.0f);
        const float width = m_window.hasCustomTitleBar() ? std::min(m_menuBar.getPreferredSize().x, space) : size.x;

        place(m_menuBar, {}, {width, size.y});
    }

    void TitleBar::onDraw(Canvas& canvas)
    {
        if(!m_window.hasCustomTitleBar())
            return;

        const Theme& theme = getTheme();
        const math::Vec2 size = getSize();

        canvas.drawRect({}, size, theme.popup);
        canvas.drawRect({0.0f, size.y - 1.0f}, {size.x, 1.0f}, theme.border);
        drawTitle(canvas);

        float x = size.x - getButtonsWidth();

        for(const TitleBarPart button : m_buttons)
        {
            drawButton(canvas, button, {x, 0.0f}, {k_buttonWidth, size.y});
            x += k_buttonWidth;
        }
    }

    TitleBarPart TitleBar::findPart(math::Vec2 position) const
    {
        const math::Vec2 size = getSize();
        const math::Vec2 local = position / m_scale - getRootPosition();

        if(local.x < 0.0f || local.y < 0.0f || local.x >= size.x || local.y >= size.y)
            return TitleBarPart::None;

        const float fromButtons = local.x - (size.x - getButtonsWidth());

        if(fromButtons >= 0.0f)
            return m_buttons[std::min(static_cast<size_t>(fromButtons / k_buttonWidth), m_buttons.size() - 1)];

        return local.x < m_menuBar.getSize().x ? TitleBarPart::None : TitleBarPart::Drag;
    }

    float TitleBar::getButtonsWidth() const
    {
        return k_buttonWidth * static_cast<float>(m_buttons.size());
    }

    void TitleBar::drawTitle(Canvas& canvas) const
    {
        const Font* font = getFont();
        const math::Vec2 size = getSize();
        const float left = m_menuBar.getSize().x + k_titleGap;
        const float right = size.x - getButtonsWidth() - k_titleGap;

        if(!font || right - left < k_minTitleWidth)
            return;

        const Theme& theme = getTheme();
        const std::string text = shorten(*font, m_title, right - left, Elide::End);
        const math::Vec2 textSize = font->measure(text);
        const float centered = (size.x - textSize.x) * 0.5f;
        const float x = std::max(std::min(centered, right - textSize.x), left);

        canvas.drawText(*font, {x, (size.y - textSize.y) * 0.5f}, text, m_state.focused ? theme.text : theme.textDim);
    }

    void TitleBar::drawButton(Canvas& canvas, TitleBarPart button, math::Vec2 position, math::Vec2 size) const
    {
        const Theme& theme = getTheme();
        const bool hovered = m_state.hovered == button;
        const bool pressed = m_state.pressed == button;

        if(hovered && button == TitleBarPart::Close)
            canvas.drawRect(position, size, theme.danger);
        else if(hovered)
            canvas.drawRect(position, size, pressed ? theme.framePressed : theme.frameHovered);

        const Color color = hovered || m_state.focused ? theme.text : theme.textDim;
        const math::Vec2 icon = position + glm::floor((size - k_iconSize) * 0.5f);

        switch(button)
        {
            case TitleBarPart::Minimize:
                canvas.drawRect(icon + math::Vec2(0.0f, k_iconSize * 0.5f), {k_iconSize, 1.0f}, color);
                break;

            case TitleBarPart::Maximize:
                if(m_state.maximized)
                    drawRestoreIcon(canvas, icon, color);
                else
                    canvas.drawBorder(icon, math::Vec2(k_iconSize), color);
                break;

            case TitleBarPart::Close:
                canvas.drawLine(icon, icon + k_iconSize, color);
                canvas.drawLine(icon + math::Vec2(k_iconSize, 0.0f), icon + math::Vec2(0.0f, k_iconSize), color);
                break;

            default:
                break;
        }
    }

    void TitleBar::drawRestoreIcon(Canvas& canvas, math::Vec2 position, Color color)
    {
        constexpr float k_offset = 2.0f;
        constexpr float k_square = k_iconSize - k_offset;

        canvas.drawBorder(position + math::Vec2(0.0f, k_offset), math::Vec2(k_square), color);
        canvas.drawRect(position + math::Vec2(k_offset, 0.0f), {k_square, 1.0f}, color);
        canvas.drawRect(position + math::Vec2(k_offset, 1.0f), {1.0f, k_offset - 1.0f}, color);
        canvas.drawRect(position + math::Vec2(k_iconSize - 1.0f, 1.0f), {1.0f, k_square - 1.0f}, color);
        canvas.drawRect(position + math::Vec2(k_square, k_square - 1.0f), {k_offset - 1.0f, 1.0f}, color);
    }
} //namespace vlx::ui
