#ifndef VLX_UI_COLOR_PICKER_HPP
#define VLX_UI_COLOR_PICKER_HPP

#include "color.hpp"
#include "widget.hpp"

#include <array>
#include <functional>

namespace vlx::ui
{
    class NumberField;
    class Popup;

    class ColorPicker : public Widget
    {
    public:
        explicit ColorPicker(Color color = {});

        void setColor(Color color);

        Color getColor() const;
        bool isOpen() const;

        std::function<void(Color)> onChanged;
        std::function<void(Color)> onFinished;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
        void onMouseEnter() override;
        void onMouseLeave() override;
        void onMousePress(math::Vec2 position) override;

        bool acceptsFocus() const override;
        void onFocusGained() override;
        void onFocusLost() override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        class Square;
        class HueBar;
        class HexField;

        void open();
        void createPopup();
        void showColor();
        void updateHsv();
        void change(Color color);
        void changeHsv(float hue, float saturation, float value);
        void finish();

        Color m_color;
        float m_hue{0.0f};
        float m_saturation{0.0f};
        float m_value{1.0f};
        Popup* m_popup{nullptr};
        HexField* m_hex{nullptr};
        std::array<NumberField*, 3> m_channels{};
        bool m_hovered{false};
        bool m_focused{false};
        bool m_changed{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_COLOR_PICKER_HPP
