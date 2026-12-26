#ifndef VLX_UI_PROGRESS_BAR_HPP
#define VLX_UI_PROGRESS_BAR_HPP

#include "color.hpp"
#include "widget.hpp"

#include <optional>
#include <string>

namespace vlx::ui
{
    class ProgressBar : public Widget
    {
    public:
        explicit ProgressBar(float value = 0.0f);

        void setValue(float value);
        void setText(std::string text);
        void setColor(Color color);

        float getValue() const;
        const std::string& getText() const;
        Color getColor() const;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;

    private:
        std::string m_text;
        std::optional<Color> m_color;
        float m_value{0.0f};
    };
} //namespace vlx::ui

#endif //VLX_UI_PROGRESS_BAR_HPP
