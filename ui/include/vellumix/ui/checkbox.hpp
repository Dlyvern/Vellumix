#ifndef VLX_UI_CHECKBOX_HPP
#define VLX_UI_CHECKBOX_HPP

#include "widget.hpp"

#include <functional>
#include <string>

namespace vlx::ui
{
    class Checkbox : public Widget
    {
    public:
        explicit Checkbox(std::string text = {});

        void setText(std::string text);
        void setChecked(bool checked);

        const std::string& getText() const;
        bool isChecked() const;

        std::function<void(bool)> onChanged;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
        void onMouseEnter() override;
        void onMouseLeave() override;
        void onMouseRelease(bool inside) override;

        bool acceptsFocus() const override;
        void onFocusGained() override;
        void onFocusLost() override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        void toggle();

        std::string m_text;
        bool m_checked{false};
        bool m_hovered{false};
        bool m_focused{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_CHECKBOX_HPP
