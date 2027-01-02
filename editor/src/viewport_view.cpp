#include "viewport_view.hpp"

#include "vellumix/ui/canvas.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace vlx::editor
{
    ViewportView::ViewportView(graph::RenderGraph& renderGraph, float scale, SceneSelection& selection, history::History& history, DecalPlacer& decalPlacer, const EditorSettings& settings) : m_renderGraph(renderGraph), m_scale(scale), m_decalPlacer(decalPlacer), m_gizmo(selection, history, settings), m_volumeOutline(selection)
    {
        m_loadingNotice = &add<LoadingNotice>();
    }

    void ViewportView::setTarget(graph::TargetHandle target)
    {
        m_target = target;
        requestLayout();
    }

    void ViewportView::setFixedSize(std::optional<gpu::Extent2D> size)
    {
        m_fixedSize = size;

        if(m_fixedSize && m_target.valid())
            m_renderGraph.resizeTarget(m_target, *m_fixedSize);

        requestLayout();
    }

    void ViewportView::setCamera(const engine::Camera* camera)
    {
        m_gizmo.setCamera(camera);
        m_volumeOutline.setCamera(camera);
        m_decalPlacer.setCamera(camera);
    }

    void ViewportView::setFrameColor(std::optional<ui::Color> color)
    {
        if(color == m_frameColor)
            return;

        m_frameColor = color;
        requestRedraw();
    }

    void ViewportView::setGameInput(bool gameInput)
    {
        m_gameInput = gameInput;
    }

    void ViewportView::setEditable(bool editable)
    {
        m_editable = editable;
        requestRedraw();
    }

    void ViewportView::update()
    {
        if(!m_target.valid())
            return;

        if(m_gizmo.isDragging())
            m_gizmo.drag(m_mouse, getModifiers().control);
        else
            m_gizmo.hover(m_hovered && m_editable ? std::optional(m_mouse) : std::nullopt);

        m_volumeOutline.setDraggedDecal(m_decalPlacer.getBox());

        const Picture picture = getPicture();

        const bool hasGizmoChanged = m_gizmo.update(picture.position, picture.size);
        const bool hasOutlineChanged = m_volumeOutline.update(picture.position, picture.size);

        if(hasGizmoChanged || hasOutlineChanged)
            requestRedraw();
    }

    bool ViewportView::isHovered() const
    {
        return m_hovered;
    }

    Gizmo& ViewportView::getGizmo()
    {
        return m_gizmo;
    }

    LoadingNotice& ViewportView::getLoadingNotice()
    {
        return *m_loadingNotice;
    }

    void ViewportView::placeLoadingNotice()
    {
        constexpr float k_margin = 12.0f;

        const math::Vec2 room = glm::max(getSize() - k_margin * 2.0f, math::Vec2(0.0f));
        const math::Vec2 size = glm::min(m_loadingNotice->getPreferredSize(), room);
        place(*m_loadingNotice, getSize() - size - k_margin, size);
    }

    void ViewportView::onLayout()
    {
        placeLoadingNotice();

        if(!m_target.valid() || m_fixedSize)
            return;

        const math::Vec2 pixels = glm::max(glm::round(getSize() * m_scale), math::Vec2(1.0f));
        m_renderGraph.resizeTarget(m_target, {static_cast<uint32_t>(pixels.x), static_cast<uint32_t>(pixels.y)});
    }

    void ViewportView::onDraw(ui::Canvas& canvas)
    {
        constexpr float k_frameThickness = 3.0f;

        if(!m_target.valid())
            return;

        const Picture picture = getPicture();
        canvas.drawTexture(m_renderGraph.getTextureIndex(m_target), picture.position, picture.size);

        if(const ui::Font* font = getFont(); font && m_editable)
        {
            canvas.pushClip(picture.position, picture.size);
            m_volumeOutline.draw(canvas, getTheme());
            m_gizmo.draw(canvas, *font, getTheme());
            canvas.popClip();
        }

        if(m_frameColor)
            canvas.drawBorder({}, getSize(), *m_frameColor, k_frameThickness);
    }

    bool ViewportView::acceptsFocus() const
    {
        return true;
    }

    bool ViewportView::acceptsTabFocus() const
    {
        return false;
    }

    void ViewportView::onMouseEnter()
    {
        m_hovered = true;
    }

    void ViewportView::onMouseLeave()
    {
        m_hovered = false;
    }

    void ViewportView::onMouseMove(math::Vec2 position)
    {
        constexpr float k_clickDistance = 3.0f;

        m_mouse = position;

        if(glm::distance(m_mouse, m_pressPosition) >= k_clickDistance)
            m_canPick = false;
    }

    void ViewportView::onMousePress(math::Vec2 position)
    {
        m_mouse = position;
        m_pressPosition = position;
        m_canPick = m_editable && !m_gizmo.press(position);
        m_doubleClicked = false;
    }

    void ViewportView::onMouseRelease(bool inside)
    {
        if(m_gizmo.isDragging())
        {
            m_gizmo.drag(m_mouse, getModifiers().control);
            m_gizmo.release();
        }

        if(std::exchange(m_canPick, false) && inside)
            pick(m_mouse);
    }

    void ViewportView::onDoubleClick(math::Vec2 position)
    {
        m_doubleClicked = true;
    }

    bool ViewportView::onKeyPress(const ui::KeyEvent& event)
    {
        return m_gameInput && !(isEditorKey && isEditorKey(event));
    }

    bool ViewportView::onDragOver(const ui::DragData& data, math::Vec2 position)
    {
        const std::optional<math::Vec2> place = findPlace(position);

        if(m_editable && place)
            return m_decalPlacer.aim(data, *place);

        m_decalPlacer.cancel();
        return false;
    }

    void ViewportView::onDragLeave()
    {
        m_decalPlacer.cancel();
    }

    void ViewportView::onDrop(const ui::DragData& data, math::Vec2 position)
    {
        const std::optional<math::Vec2> place = findPlace(position);

        if(m_editable && place)
            m_decalPlacer.drop(data, *place);
    }

    ViewportView::Picture ViewportView::getPicture() const
    {
        const gpu::Extent2D extent = m_renderGraph.getExtent(m_target);
        math::Vec2 size = math::Vec2(extent.width, extent.height) / m_scale;

        if(m_fixedSize)
        {
            const math::Vec2 fit = getSize() / size;
            size *= std::min(fit.x, fit.y);
        }

        const math::Vec2 origin = getRootPosition();
        const math::Vec2 corner = glm::round((origin + (getSize() - size) * 0.5f) * m_scale) / m_scale;
        return {corner - origin, size};
    }

    std::optional<math::Vec2> ViewportView::findPlace(math::Vec2 position) const
    {
        if(!m_target.valid())
            return std::nullopt;

        const Picture picture = getPicture();
        const math::Vec2 place = (position - picture.position) / picture.size;

        if(place.x < 0.0f || place.y < 0.0f || place.x >= 1.0f || place.y >= 1.0f)
            return std::nullopt;

        return place;
    }

    void ViewportView::pick(math::Vec2 position)
    {
        const std::optional<math::Vec2> place = findPlace(position);

        if(!onPicked || !place)
            return;

        const gpu::Extent2D extent = m_renderGraph.getExtent(m_target);
        const math::Vec2 pixel = *place * math::Vec2(extent.width, extent.height);

        onPicked(static_cast<uint32_t>(pixel.x), static_cast<uint32_t>(pixel.y), m_doubleClicked);
    }
} //namespace vlx::editor
