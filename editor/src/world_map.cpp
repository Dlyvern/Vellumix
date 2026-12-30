#include "world_map.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vlx::editor
{
    using engine::CellPlace;
    using engine::CellState;

    static constexpr float k_cell = CellPlace::k_size;

    void WorldMap::setCells(Cells cells)
    {
        if(cells == m_cells)
            return;

        m_cells = std::move(cells);

        std::set<CellPlace> selected = m_selected;
        std::erase_if(selected, [this](const CellPlace& place) { return !m_cells.contains(place); });
        select(std::move(selected));

        if(m_isFitted)
            showAll();

        requestRedraw();
    }

    void WorldMap::setPicture(WorldPicture picture)
    {
        m_picture = std::move(picture);

        if(m_isFitted)
            showAll();

        requestRedraw();
    }

    void WorldMap::setCamera(const math::Vec3& position, const math::Vec3& forward)
    {
        const math::Vec2 place(position.x, position.z);
        const math::Vec2 direction(forward.x, forward.z);

        if(place == m_cameraPosition && direction == m_cameraForward)
            return;

        m_cameraPosition = place;
        m_cameraForward = direction;
        requestRedraw();
    }

    void WorldMap::showAll()
    {
        constexpr float k_margin = 12.0f;

        const Area area = findWorldArea();
        const math::Vec2 space = glm::max(getSize() - k_margin * 2.0f, math::Vec2(1.0f)) / (area.max - area.min);

        m_center = (area.min + area.max) * 0.5f;
        m_zoom = std::min(space.x, space.y);
        m_isFitted = true;
        requestRedraw();
    }

    const std::set<CellPlace>& WorldMap::getSelected() const
    {
        return m_selected;
    }

    math::Vec2 WorldMap::toWorld(math::Vec2 point) const
    {
        return m_center + (point - getSize() * 0.5f) / m_zoom;
    }

    math::Vec2 WorldMap::toPoint(math::Vec2 world) const
    {
        return (world - m_center) * m_zoom + getSize() * 0.5f;
    }

    void WorldMap::onLayout()
    {
        Widget::onLayout();

        if(m_isFitted)
            showAll();
    }

    void WorldMap::onDraw(ui::Canvas& canvas)
    {
        canvas.pushClip({}, getSize());
        canvas.drawRect({}, getSize(), getTheme().background);

        if(const ui::Bitmap* bitmap = m_picture.getBitmap())
            canvas.drawBitmap(*bitmap, toPoint(m_picture.getCorner()), m_picture.getSize() * m_zoom, math::Vec2(0.0f), math::Vec2(1.0f));

        drawCells(canvas, m_drag ? findSelected(*m_drag) : m_selected);
        drawCamera(canvas);

        if(m_drag)
            drawArea(canvas, toPoint(m_drag->start), toPoint(m_drag->end));

        canvas.popClip();
    }

    bool WorldMap::onScroll(math::Vec2 position, float delta)
    {
        constexpr float k_step = 1.2f;
        constexpr float k_smallest = 0.001f;
        constexpr float k_largest = 20.0f;

        if(m_grab || m_drag)
            return true;

        const math::Vec2 world = toWorld(position);
        m_zoom = std::clamp(m_zoom * std::pow(k_step, delta), k_smallest, k_largest);
        lookAt(world, position);
        return true;
    }

    void WorldMap::onMousePress(math::Vec2 position)
    {
        const math::Vec2 world = toWorld(position);
        m_drag = Drag{world, world, getModifiers().control};
        requestRedraw();
    }

    void WorldMap::onMouseMove(math::Vec2 position)
    {
        const math::Vec2 world = toWorld(position);
        std::optional<CellPlace> hovered = CellPlace::find({world.x, 0.0f, world.y});

        if(hovered && !m_cells.contains(*hovered))
            hovered.reset();

        if(m_drag)
            m_drag->end = world;

        if(m_drag || hovered != m_hovered)
            requestRedraw();

        m_hovered = hovered;
    }

    void WorldMap::onMouseRelease(bool inside)
    {
        if(const std::optional<Drag> drag = std::exchange(m_drag, std::nullopt))
            select(findSelected(*drag));

        requestRedraw();
    }

    void WorldMap::onMouseLeave()
    {
        m_hovered.reset();
        requestRedraw();
    }

    void WorldMap::onDoubleClick(math::Vec2 position)
    {
        if(onVisited)
            onVisited(toWorld(position));
    }

    bool WorldMap::onMiddlePress(math::Vec2 position)
    {
        m_grab = toWorld(position);
        return true;
    }

    void WorldMap::onMiddleMove(math::Vec2 position)
    {
        if(m_grab)
            lookAt(*m_grab, position);
    }

    void WorldMap::onMiddleRelease()
    {
        m_grab.reset();
    }

    WorldMap::Area WorldMap::findWorldArea() const
    {
        std::optional<Area> area;

        const auto add = [&area](math::Vec2 corner, math::Vec2 size)
        {
            area = area ? Area{glm::min(area->min, corner), glm::max(area->max, corner + size)} : Area{corner, corner + size};
        };

        for(const auto& [place, state] : m_cells)
            add(place.getCorner(), math::Vec2(k_cell));

        if(m_picture.getBitmap())
            add(m_picture.getCorner(), m_picture.getSize());

        if(!area)
            add(CellPlace{0, 0}.getCorner(), math::Vec2(k_cell));

        return *area;
    }

    std::set<CellPlace> WorldMap::findCells(const Drag& drag) const
    {
        const math::Vec2 from = glm::min(drag.start, drag.end);
        const math::Vec2 to = glm::max(drag.start, drag.end);
        std::set<CellPlace> found;

        for(const auto& [place, state] : m_cells)
        {
            const math::Vec2 corner = place.getCorner();

            if(corner.x <= to.x && corner.y <= to.y && corner.x + k_cell > from.x && corner.y + k_cell > from.y)
                found.insert(place);
        }

        return found;
    }

    std::set<CellPlace> WorldMap::findSelected(const Drag& drag) const
    {
        constexpr float k_clickDistance = 4.0f;

        std::set<CellPlace> found = findCells(drag);

        if(!drag.adds)
            return found;

        const math::Vec2 distance = glm::abs(drag.end - drag.start) * m_zoom;
        const bool isClick = std::max(distance.x, distance.y) < k_clickDistance;
        std::set<CellPlace> selected = m_selected;

        for(const CellPlace& place : found)
        {
            if(!selected.insert(place).second && isClick)
                selected.erase(place);
        }

        return selected;
    }

    void WorldMap::select(std::set<CellPlace> places)
    {
        if(places == m_selected)
            return;

        m_selected = std::move(places);
        requestRedraw();

        if(onSelectionChanged)
            onSelectionChanged();
    }

    void WorldMap::lookAt(math::Vec2 world, math::Vec2 point)
    {
        const Area area = findWorldArea();
        const math::Vec2 center = world - (point - getSize() * 0.5f) / m_zoom;

        m_center = glm::clamp(center, area.min - k_cell, area.max + k_cell);
        m_isFitted = false;
        requestRedraw();
    }

    void WorldMap::drawCells(ui::Canvas& canvas, const std::set<CellPlace>& selected) const
    {
        constexpr float k_smallestWithBorder = 6.0f;

        const ui::Theme& theme = getTheme();
        const math::Vec2 size(k_cell * m_zoom);
        const bool hasBorders = size.x >= k_smallestWithBorder;

        for(const auto& [place, state] : m_cells)
        {
            const math::Vec2 corner = toPoint(place.getCorner());

            if(!canvas.isVisible(corner, size))
                continue;

            const bool isSelected = selected.contains(place);

            if(state == CellState::Unloaded)
                canvas.drawRect(corner, size, fade(theme.background, 0.65f));
            else if(state != CellState::Loaded)
                canvas.drawRect(corner, size, fade(theme.accent, 0.25f));

            if(isSelected)
                canvas.drawRect(corner, size, fade(theme.accent, 0.2f));

            if(hasBorders)
                canvas.drawBorder(corner, size, isSelected ? theme.accent : state == CellState::Loaded ? theme.borderHovered : theme.border);
        }

        if(m_hovered && !m_drag)
            canvas.drawBorder(toPoint(m_hovered->getCorner()), size, theme.accentHovered);
    }

    void WorldMap::drawCamera(ui::Canvas& canvas) const
    {
        constexpr float k_length = 9.0f;
        constexpr float k_width = 6.0f;
        constexpr float k_shortest = 0.001f;

        const float length = glm::length(m_cameraForward);
        const math::Vec2 forward = length > k_shortest ? m_cameraForward / length : math::Vec2(0.0f, -1.0f);
        const math::Vec2 side(-forward.y, forward.x);
        const math::Vec2 center = glm::clamp(toPoint(m_cameraPosition), math::Vec2(k_length), glm::max(getSize() - k_length, math::Vec2(k_length)));
        const math::Vec2 back = center - forward * k_length * 0.7f;

        const auto drawArrow = [&](float grow, ui::Color color)
        {
            canvas.drawTriangle(center + forward * (k_length + grow * 1.6f), back + side * (k_width + grow) - forward * grow, back - side * (k_width + grow) - forward * grow, color);
        };

        drawArrow(2.0f, getTheme().accentText);
        drawArrow(0.0f, getTheme().text);
    }

    void WorldMap::drawArea(ui::Canvas& canvas, math::Vec2 from, math::Vec2 to) const
    {
        const math::Vec2 corner = glm::min(from, to);
        const math::Vec2 size = glm::abs(to - from);

        canvas.drawRect(corner, size, fade(getTheme().accent, 0.12f));
        canvas.drawBorder(corner, size, getTheme().accent);
    }

    ui::Color WorldMap::fade(ui::Color color, float share)
    {
        color.a = static_cast<uint8_t>(std::lround(255.0f * share));
        return color;
    }
} //namespace vlx::editor
