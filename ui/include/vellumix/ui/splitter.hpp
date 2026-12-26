#ifndef VLX_UI_SPLITTER_HPP
#define VLX_UI_SPLITTER_HPP

#include "widget.hpp"

#include <functional>

namespace vlx::ui
{
    class Splitter : public Widget
    {
    public:
        explicit Splitter(Direction direction = Direction::Row);

        void setSplit(float firstSize);
        void setMinSizes(float first, float second);

        Widget& getFirst();
        Widget& getSecond();
        float getSplit() const;
        Direction getDirection() const;

        std::function<void(float)> onChanged;
        std::function<void(float)> onFinished;

    protected:
        math::Vec2 measure() const override;
        void onLayout() override;

    private:
        class Pane;
        class Handle;

        int getAxis() const;
        float fit(float split) const;

        Direction m_direction{Direction::Row};
        Pane* m_first{nullptr};
        Pane* m_second{nullptr};
        Handle* m_handle{nullptr};
        float m_split{200.0f};
        float m_minFirst{50.0f};
        float m_minSecond{50.0f};
    };
} //namespace vlx::ui

#endif //VLX_UI_SPLITTER_HPP
