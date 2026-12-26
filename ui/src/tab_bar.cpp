#include "vellumix/ui/tab_bar.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"

#include <cmath>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_padding = 14.0f;
        constexpr float k_underline = 2.0f;
    } //namespace

    void TabBar::addTab(std::string text)
    {
        m_tabs.push_back(std::move(text));
        requestLayout();
    }

    void TabBar::setSelected(size_t index)
    {
        if(index >= m_tabs.size() || index == m_selected)
            return;

        m_selected = index;
        requestRedraw();
    }

    size_t TabBar::getSelected() const
    {
        return m_selected;
    }

    size_t TabBar::getTabCount() const
    {
        return m_tabs.size();
    }

    math::Vec2 TabBar::measure() const
    {
        float width = 0.0f;

        for(const std::string& tab : m_tabs)
            width += getTabWidth(tab);

        return {width, 40.0f};
    }

    void TabBar::onDraw(Canvas& canvas)
    {
        const math::Vec2 size = getSize();
        const Theme& theme = getTheme();
        canvas.drawRect({0.0f, size.y - 1.0f}, {size.x, 1.0f}, theme.border);

        const Font* font = getFont();

        if(!font)
            return;

        float x = 0.0f;

        for(size_t i = 0; i < m_tabs.size(); ++i)
        {
            const float width = getTabWidth(m_tabs[i]);
            const bool bright = i == m_selected || i == m_hovered;
            const math::Vec2 position(x + k_padding, (size.y - font->getLineHeight()) * 0.5f);

            canvas.drawText(*font, position, m_tabs[i], bright ? theme.text : theme.textDim);

            if(i == m_selected)
                canvas.drawRect({x, size.y - k_underline}, {width, k_underline}, theme.accent);

            x += width;
        }
    }

    void TabBar::onMouseMove(math::Vec2 position)
    {
        setHovered(findTab(position));
    }

    void TabBar::onMouseLeave()
    {
        setHovered(std::nullopt);
    }

    void TabBar::onMousePress(math::Vec2 position)
    {
        const std::optional<size_t> tab = findTab(position);

        if(!tab || *tab == m_selected)
            return;

        setSelected(*tab);

        if(onSelected)
            onSelected(*tab);
    }

    float TabBar::getTabWidth(const std::string& text) const
    {
        const Font* font = getFont();
        return font ? std::ceil(font->measure(text).x) + k_padding * 2.0f : 0.0f;
    }

    std::optional<size_t> TabBar::findTab(math::Vec2 position) const
    {
        if(position.x < 0.0f || position.y < 0.0f || position.y >= getSize().y)
            return std::nullopt;

        float right = 0.0f;

        for(size_t i = 0; i < m_tabs.size(); ++i)
        {
            right += getTabWidth(m_tabs[i]);

            if(position.x < right)
                return i;
        }

        return std::nullopt;
    }

    void TabBar::setHovered(std::optional<size_t> index)
    {
        if(index == m_hovered)
            return;

        m_hovered = index;
        requestRedraw();
    }
} //namespace vlx::ui
