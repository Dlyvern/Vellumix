#ifndef VLX_UI_NUMBER_FIELD_HPP
#define VLX_UI_NUMBER_FIELD_HPP

#include "widget.hpp"

#include <functional>
#include <limits>
#include <string>
#include <string_view>

namespace vlx::ui
{
    class NumberField : public Widget
    {
    public:
        explicit NumberField(float value = 0.0f);

        void setValue(float value);
        void setRange(float min, float max);
        void setSpeed(float unitsPerPoint);
        void setDecimals(int decimals);
        void setSuffix(std::string suffix);

        float getValue() const;
        float getMin() const;
        float getMax() const;
        float getSpeed() const;
        int getDecimals() const;
        const std::string& getSuffix() const;
        bool isTyping() const;

        std::function<void(float)> onChanged;
        std::function<void(float)> onFinished;

    protected:
        math::Vec2 measure() const override;
        void onLayout() override;
        void onDraw(Canvas& canvas) override;
        void onMouseEnter() override;
        void onMouseLeave() override;
        void onMouseMove(math::Vec2 position) override;
        void onMousePress(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;
        void onDoubleClick(math::Vec2 position) override;

        bool acceptsFocus() const override;
        void onFocusGained() override;
        void onFocusLost() override;
        void onText(std::u32string_view text) override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        class Editor;

        void startTyping();
        void stopTyping(bool keep);
        bool change(float value);

        Editor* m_editor{nullptr};
        std::string m_suffix;
        float m_value{0.0f};
        float m_min{std::numeric_limits<float>::lowest()};
        float m_max{std::numeric_limits<float>::max()};
        float m_speed{0.1f};
        int m_decimals{2};
        float m_dragValue{0.0f};
        float m_dragX{0.0f};
        bool m_hovered{false};
        bool m_focused{false};
        bool m_pressed{false};
        bool m_dragging{false};
        bool m_changed{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_NUMBER_FIELD_HPP
