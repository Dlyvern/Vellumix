#include "vellumix/ui/scroll_area.hpp"

#include "vellumix/ui/canvas.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_barWidth = 8.0f;
        constexpr float k_barGap = 8.0f;
        constexpr float k_minThumb = 24.0f;
        constexpr float k_wheelStep = 60.0f;
        constexpr float k_revealGap = 8.0f;
        constexpr float k_dragZone = 28.0f;
        constexpr float k_dragStep = 14.0f;
    } //namespace

    class ScrollArea::Bar : public Widget
    {
    public:
        explicit Bar(ScrollArea& area) : m_area(area)
        {

        }

    protected:
        void onDraw(Canvas& canvas) override
        {
            const Color color = m_hovered || m_dragging ? getTheme().borderHovered : getTheme().border;
            canvas.drawRect({0.0f, getThumbTop()}, {getSize().x, getThumbHeight()}, color, k_barWidth * 0.5f);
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

        void onMousePress(math::Vec2 position) override
        {
            const float offset = position.y - getThumbTop();
            const bool onThumb = offset >= 0.0f && offset < getThumbHeight();

            m_dragging = true;
            m_grab = onThumb ? offset : getThumbHeight() * 0.5f;
            onMouseMove(position);
        }

        void onMouseMove(math::Vec2 position) override
        {
            const float track = getSize().y - getThumbHeight();

            if(m_dragging && track > 0.0f)
                m_area.setScroll((position.y - m_grab) / track * m_area.getMaxScroll());
        }

        void onMouseRelease(bool inside) override
        {
            m_dragging = false;
            requestRedraw();
        }

    private:
        float getThumbHeight() const
        {
            const float height = getSize().y;
            const float visible = height / std::max(height + m_area.getMaxScroll(), 1.0f);
            return std::min(std::max(height * visible, k_minThumb), height);
        }

        float getThumbTop() const
        {
            const float maxScroll = m_area.getMaxScroll();
            return maxScroll > 0.0f ? (getSize().y - getThumbHeight()) * m_area.getScroll() / maxScroll : 0.0f;
        }

        ScrollArea& m_area;
        float m_grab{0.0f};
        bool m_hovered{false};
        bool m_dragging{false};
    };

    ScrollArea::ScrollArea()
    {
        m_content = &add<Widget>();
        m_bar = &add<Bar>(*this);
    }

    void ScrollArea::setScroll(float scroll)
    {
        scroll = std::max(scroll, 0.0f);

        if(scroll == m_scroll)
            return;

        m_scroll = scroll;
        requestLayout();
    }

    Widget& ScrollArea::getContent()
    {
        return *m_content;
    }

    float ScrollArea::getScroll() const
    {
        return m_scroll;
    }

    float ScrollArea::getMaxScroll() const
    {
        return m_maxScroll;
    }

    math::Vec2 ScrollArea::measure() const
    {
        return m_content->getPreferredSize();
    }

    void ScrollArea::onLayout()
    {
        const math::Vec2 size = getSize();
        const float height = m_content->getPreferredSize().y;

        m_maxScroll = std::max(height - size.y, 0.0f);
        m_scroll = std::min(m_scroll, m_maxScroll);

        const bool scrolls = m_maxScroll > 0.0f;
        const float width = scrolls ? std::max(size.x - k_barWidth - k_barGap, 0.0f) : size.x;

        place(*m_content, {0.0f, -std::round(m_scroll)}, {width, std::max(height, size.y)});
        place(*m_bar, {size.x - k_barWidth, 0.0f}, scrolls ? math::Vec2(k_barWidth, size.y) : math::Vec2(0.0f));
    }

    bool ScrollArea::clipsChildren() const
    {
        return true;
    }

    bool ScrollArea::onScroll(math::Vec2 position, float delta)
    {
        if(m_maxScroll <= 0.0f)
            return false;

        setScroll(std::min(m_scroll - delta * k_wheelStep, m_maxScroll));
        return true;
    }

    void ScrollArea::onReveal(math::Vec2 position, math::Vec2 size)
    {
        const float above = position.y - k_revealGap;
        const float below = position.y + size.y + k_revealGap - getSize().y;

        if(above < 0.0f)
            setScroll(m_scroll + above);
        else if(below > 0.0f)
            setScroll(std::min(m_scroll + below, m_maxScroll));
    }

    bool ScrollArea::onDragScroll(math::Vec2 position)
    {
        const float height = getSize().y;
        const float zone = std::min(k_dragZone, height * 0.25f);

        if(zone <= 0.0f)
            return false;

        const float above = std::clamp((zone - position.y) / zone, 0.0f, 1.0f);
        const float below = std::clamp((position.y - height + zone) / zone, 0.0f, 1.0f);
        const float scroll = std::clamp(m_scroll + (below - above) * k_dragStep, 0.0f, m_maxScroll);
        const bool scrolls = scroll != m_scroll;

        setScroll(scroll);
        return scrolls;
    }
} //namespace vlx::ui
