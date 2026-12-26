#ifndef VLX_UI_SLIDER_HPP
#define VLX_UI_SLIDER_HPP

#include "widget.hpp"

#include <functional>

namespace vlx::ui
{
    class Slider : public Widget
    {
    public:
        explicit Slider(float min = 0.0f, float max = 1.0f);

        void setRange(float min, float max);
        void setStep(float step);
        void setValue(float value);

        float getMin() const;
        float getMax() const;
        float getStep() const;
        float getValue() const;

        std::function<void(float)> onChanged;
        std::function<void(float)> onFinished;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
        void onMouseEnter() override;
        void onMouseLeave() override;
        void onMouseMove(math::Vec2 position) override;
        void onMousePress(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;

        bool acceptsFocus() const override;
        void onFocusGained() override;
        void onFocusLost() override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        float snap(float value) const;
        float getTrackLength() const;
        float getThumbCenter() const;
        bool change(float value);
        void changeAndFinish(float value);

        float m_min{0.0f};
        float m_max{1.0f};
        float m_step{0.0f};
        float m_value{0.0f};
        float m_grab{0.0f};
        bool m_hovered{false};
        bool m_focused{false};
        bool m_dragging{false};
        bool m_changed{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_SLIDER_HPP
