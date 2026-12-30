#ifndef VLX_UI_BUTTON_HPP
#define VLX_UI_BUTTON_HPP

#include "icon_function.hpp"
#include "label.hpp"
#include "widget.hpp"

#include <functional>
#include <string>
#include <utility>

namespace vlx::ui
{
    enum class ButtonStyle
    {
        Normal,
        Accent,
        Danger
    };

    class Button : public Widget
    {
    public:
        explicit Button(std::string text);

        void setText(std::string text);
        void setIcon(IconFunction icon);
        void setStyle(ButtonStyle style);
        void setElide(Elide elide);

        const std::string& getText() const;
        IconFunction getIcon() const;
        ButtonStyle getStyle() const;

        std::function<void()> onClicked;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
        void onMouseEnter() override;
        void onMouseLeave() override;
        void onMousePress(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;

    private:
        std::string m_text;
        IconFunction m_icon{nullptr};
        ButtonStyle m_style{ButtonStyle::Normal};
        Elide m_elide{Elide::End};
        bool m_hovered{false};
        bool m_pressed{false};
    };
} //namespace vlx::ui


#endif //VLX_UI_BUTTON_HPP