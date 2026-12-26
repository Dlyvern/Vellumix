#include "path_bar.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"

#include <algorithm>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_height = 32.0f;
        constexpr float k_padding = 6.0f;
        constexpr float k_partHeight = 24.0f;
        constexpr const char* k_separator = "/";
    } //namespace

    void PathBar::setParts(std::vector<Part> parts)
    {
        m_parts = std::move(parts);
        m_hovered.reset();
        m_pressed.reset();
        requestRedraw();
    }

    math::Vec2 PathBar::measure() const
    {
        return {0.0f, k_height};
    }

    void PathBar::onDraw(ui::Canvas& canvas)
    {
        const ui::Font* font = getFont();

        if(!font)
            return;

        const ui::Theme& theme = getTheme();
        const math::Vec2 size = getSize();
        const float textTop = (size.y - font->getLineHeight()) * 0.5f;

        canvas.pushClip({}, size);

        for(const Place& place : getPlaces())
        {
            const bool isLast = place.index + 1 == m_parts.size();
            const bool isHovered = place.index == m_hovered;

            if(isHovered)
                canvas.drawRect({place.left, (size.y - k_partHeight) * 0.5f}, {place.width, k_partHeight}, theme.frameHovered, theme.radius);

            canvas.drawText(*font, {place.left + k_padding, textTop}, m_parts[place.index].name, isLast || isHovered ? theme.text : theme.textDim);

            if(!isLast)
                canvas.drawText(*font, {place.left + place.width, textTop}, k_separator, theme.textDim);
        }

        canvas.popClip();
    }

    void PathBar::onMouseMove(math::Vec2 position)
    {
        const std::optional<size_t> hovered = findPart(position);

        if(hovered == m_hovered)
            return;

        m_hovered = hovered;
        requestRedraw();
    }

    void PathBar::onMouseLeave()
    {
        m_hovered.reset();
        requestRedraw();
    }

    void PathBar::onMousePress(math::Vec2 position)
    {
        m_pressed = findPart(position);
    }

    void PathBar::onMouseRelease(bool inside)
    {
        const std::optional<size_t> pressed = std::exchange(m_pressed, std::nullopt);

        if(!inside || !pressed || pressed != m_hovered || !onClicked)
            return;

        const std::string key = m_parts[*pressed].key;
        onClicked(key);
    }

    std::vector<PathBar::Place> PathBar::getPlaces() const
    {
        const ui::Font* font = getFont();
        std::vector<Place> places;

        if(!font)
            return places;

        const float separator = font->measure(k_separator).x;
        float total = 0.0f;

        for(size_t i = 0; i < m_parts.size(); ++i)
        {
            const float width = font->measure(m_parts[i].name).x + k_padding * 2.0f;
            places.push_back({i, total, width});
            total += width + separator;
        }

        size_t first = 0;

        while(first + 1 < places.size() && total - places[first].left > getSize().x)
            ++first;

        const float offset = places.empty() ? 0.0f : places[first].left;
        places.erase(places.begin(), places.begin() + static_cast<std::ptrdiff_t>(first));

        for(Place& place : places)
            place.left -= offset;

        return places;
    }

    std::optional<size_t> PathBar::findPart(math::Vec2 position) const
    {
        for(const Place& place : getPlaces())
            if(position.x >= place.left && position.x < place.left + place.width)
                return place.index;

        return std::nullopt;
    }
} //namespace vlx::editor
