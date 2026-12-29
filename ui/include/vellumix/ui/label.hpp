#ifndef VLX_UI_LABEL_HPP
#define VLX_UI_LABEL_HPP

#include "color.hpp"
#include "widget.hpp"

#include <optional>
#include <string>

namespace vlx::ui
{
    enum class TextStyle
    {
        Normal,
        Dim,
        Accent,
        Warning
    };

    enum class Elide
    {
        None,
        Start,
        Middle,
        End
    };

    class Label : public Widget
    {
    public:
        explicit Label(std::string text);

        void setText(std::string text);
        const std::string& getText() const;

        void setStyle(TextStyle style);
        TextStyle getStyle() const;

        void setColor(Color color);
        Color getColor() const;

        void setElide(Elide elide);
        Elide getElide() const;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;

    private:
        std::string m_text;
        std::optional<Color> m_color;
        TextStyle m_style{TextStyle::Normal};
        Elide m_elide{Elide::None};
    };
} //namespace vlx::ui

#endif //VLX_UI_LABEL_HPP
