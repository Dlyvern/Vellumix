#include "vellumix/ui/tooltip.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"

#include <algorithm>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr math::Vec2 k_padding(10.0f, 6.0f);
        constexpr math::Vec2 k_mouseOffset(12.0f, 20.0f);
        constexpr float k_gap = 6.0f;
    } //namespace

    void Tooltip::showNear(math::Vec2 point, math::Vec2 area, std::string text)
    {
        const Font* font = getFont();

        if(!font)
            return;

        m_text = std::move(text);

        const math::Vec2 size = glm::ceil(font->measure(m_text) + k_padding * 2.0f);
        math::Vec2 position = point + k_mouseOffset;

        if(position.y + size.y > area.y)
            position.y = point.y - size.y - k_gap;

        position.x = std::min(position.x, area.x - size.x - k_gap);

        setSize(size);
        setPosition(glm::floor(glm::max(position, math::Vec2(0.0f))));
        setVisible(true);
        requestRedraw();
    }

    void Tooltip::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        canvas.drawRect({}, getSize(), theme.popup, theme.radius);
        canvas.drawBorder({}, getSize(), theme.popupBorder, 1.0f, theme.radius);

        if(const Font* font = getFont())
            canvas.drawText(*font, k_padding, m_text, theme.text);
    }
} //namespace vlx::ui
