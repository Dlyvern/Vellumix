#include "vellumix/ui/splitter.hpp"

#include "vellumix/platform/input.hpp"
#include "vellumix/ui/canvas.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_handleSize = 9.0f;
        constexpr float k_lineSize = 1.0f;
        constexpr float k_activeLineSize = 3.0f;
    } //namespace

    class Splitter::Pane : public Widget
    {
    public:
        Pane()
        {
            setLayout({Direction::Column});
        }

    protected:
        bool clipsChildren() const override
        {
            return true;
        }
    };

    class Splitter::Handle : public Widget
    {
    public:
        explicit Handle(Splitter& splitter) : m_splitter(splitter)
        {
            setCursor(splitter.m_direction == Direction::Row ? platform::CursorShape::ResizeHorizontal : platform::CursorShape::ResizeVertical);
        }

    protected:
        void onDraw(Canvas& canvas) override
        {
            const Theme& theme = getTheme();
            const int axis = m_splitter.getAxis();

            Color color = theme.border;

            if(m_dragging)
                color = theme.accent;
            else if(m_hovered)
                color = theme.borderHovered;

            math::Vec2 size = getSize();
            math::Vec2 position(0.0f);

            size[axis] = m_dragging || m_hovered ? k_activeLineSize : k_lineSize;
            position[axis] = (k_handleSize - size[axis]) * 0.5f;
            canvas.drawRect(position, size, color);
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
            m_dragging = true;
            m_changed = false;
            m_grab = position[m_splitter.getAxis()];
            requestRedraw();
        }

        void onMouseMove(math::Vec2 position) override
        {
            if(!m_dragging)
                return;

            const float shown = m_splitter.fit(m_splitter.m_split);
            const float split = m_splitter.fit(shown + position[m_splitter.getAxis()] - m_grab);

            if(split == shown)
                return;

            m_changed = true;
            m_splitter.setSplit(split);

            if(m_splitter.onChanged)
                m_splitter.onChanged(split);
        }

        void onMouseRelease(bool inside) override
        {
            m_dragging = false;
            requestRedraw();

            if(m_changed && m_splitter.onFinished)
                m_splitter.onFinished(m_splitter.m_split);
        }

    private:
        Splitter& m_splitter;
        float m_grab{0.0f};
        bool m_hovered{false};
        bool m_dragging{false};
        bool m_changed{false};
    };

    Splitter::Splitter(Direction direction) : m_direction(direction)
    {
        m_first = &add<Pane>();
        m_second = &add<Pane>();
        m_handle = &add<Handle>(*this);
    }

    void Splitter::setSplit(float firstSize)
    {
        if(!std::isfinite(firstSize) || firstSize == m_split)
            return;

        m_split = firstSize;
        requestLayout();
    }

    void Splitter::setMinSizes(float first, float second)
    {
        m_minFirst = std::max(first, 0.0f);
        m_minSecond = std::max(second, 0.0f);
        requestLayout();
    }

    Widget& Splitter::getFirst()
    {
        return *m_first;
    }

    Widget& Splitter::getSecond()
    {
        return *m_second;
    }

    float Splitter::getSplit() const
    {
        return m_split;
    }

    Direction Splitter::getDirection() const
    {
        return m_direction;
    }

    math::Vec2 Splitter::measure() const
    {
        const int axis = getAxis();
        const math::Vec2 first = m_first->getPreferredSize();
        const math::Vec2 second = m_second->getPreferredSize();

        math::Vec2 size = glm::max(first, second);
        size[axis] = std::max(m_split, m_minFirst) + k_handleSize + std::max(second[axis], m_minSecond);
        return size;
    }

    void Splitter::onLayout()
    {
        const int axis = getAxis();
        const float split = fit(m_split);

        math::Vec2 position(0.0f);
        math::Vec2 size = getSize();

        size[axis] = split;
        place(*m_first, position, size);

        position[axis] = split;
        size[axis] = k_handleSize;
        place(*m_handle, position, size);

        position[axis] = split + k_handleSize;
        size[axis] = std::max(getSize()[axis] - position[axis], 0.0f);
        place(*m_second, position, size);
    }

    int Splitter::getAxis() const
    {
        return m_direction == Direction::Row ? 0 : 1;
    }

    float Splitter::fit(float split) const
    {
        const float space = std::max(getSize()[getAxis()] - k_handleSize, 0.0f);
        const float fitted = std::max(std::min(split, space - m_minSecond), m_minFirst);
        return std::round(std::min(fitted, space));
    }
} //namespace vlx::ui
