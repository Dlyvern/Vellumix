#include "vellumix/ui/texture_view.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::ui
{
    static constexpr float k_maxZoom = 32.0f;

    void TextureView::setTexture(uint32_t textureIndex, math::Vec2 pixels)
    {
        m_texture = textureIndex;
        requestRedraw();

        if(pixels == m_pixels)
            return;

        m_pixels = pixels;
        showAll();
    }

    void TextureView::clear()
    {
        m_texture.reset();
        m_pixels = {};
        m_look = {};
        requestRedraw();
    }

    void TextureView::setLook(const TextureLook& look)
    {
        if(look == m_look)
            return;

        const bool hasNewSize = look.copies != m_look.copies;
        m_look = look;
        requestRedraw();

        if(hasNewSize)
            showAll();
    }

    void TextureView::showAll()
    {
        m_zoom = getFittingZoom();
        m_center = m_pixels * 0.5f;
        m_fittedSize = getSize();
        requestRedraw();
    }

    const TextureLook& TextureView::getLook() const
    {
        return m_look;
    }

    float TextureView::getZoom() const
    {
        return m_zoom;
    }

    math::Vec2 TextureView::toPixel(math::Vec2 point) const
    {
        return m_center + (point - getSize() * 0.5f) * getScale() / m_zoom;
    }

    void TextureView::onLayout()
    {
        Widget::onLayout();

        if(m_fittedSize && *m_fittedSize != getSize())
            showAll();
    }

    void TextureView::onDraw(Canvas& canvas)
    {
        canvas.pushClip({}, getSize());
        canvas.drawRect({}, getSize(), getTheme().background);

        if(m_texture)
        {
            const float scale = getScale();
            const math::Vec2 origin = getRootPosition();
            const math::Vec2 corner = origin + getSize() * 0.5f - (m_center + getMargin()) * m_zoom / scale;
            const math::Vec2 size = (m_pixels + getMargin() * 2.0f) * m_zoom / scale;
            canvas.drawTexture(*m_texture, glm::round(corner * scale) / scale - origin, size, m_look);
        }

        canvas.popClip();
    }

    bool TextureView::onScroll(math::Vec2 position, float delta)
    {
        constexpr float k_step = 1.2f;
        constexpr float k_smallest = 0.25f;

        if(!m_texture || m_grab)
            return true;

        const math::Vec2 pixel = toPixel(position);
        const float zoom = std::clamp(m_zoom * std::pow(k_step, delta), std::min(getFittingZoom() * k_smallest, 1.0f), k_maxZoom);
        const bool passesFullSize = (m_zoom < 1.0f && zoom > 1.0f) || (m_zoom > 1.0f && zoom < 1.0f);

        m_zoom = passesFullSize ? 1.0f : zoom;
        lookAt(pixel, position);
        return true;
    }

    void TextureView::onMousePress(math::Vec2 position)
    {
        if(m_texture)
            m_grab = toPixel(position);
    }

    void TextureView::onMouseMove(math::Vec2 position)
    {
        if(m_grab)
            lookAt(*m_grab, position);
    }

    void TextureView::onMouseRelease(bool inside)
    {
        m_grab.reset();
    }

    bool TextureView::acceptsFocus() const
    {
        return true;
    }

    bool TextureView::acceptsTabFocus() const
    {
        return false;
    }

    float TextureView::getScale() const
    {
        return getFont() ? getFont()->getScale() : 1.0f;
    }

    float TextureView::getFittingZoom() const
    {
        constexpr float k_margin = 16.0f;

        const math::Vec2 shown = glm::max(m_pixels + getMargin() * 2.0f, math::Vec2(1.0f));
        const math::Vec2 space = glm::max(getSize() - k_margin * 2.0f, math::Vec2(1.0f)) * getScale() / shown;
        return std::min({space.x, space.y, k_maxZoom});
    }

    math::Vec2 TextureView::getMargin() const
    {
        return m_pixels * (static_cast<float>(m_look.copies) - 1.0f) * 0.5f;
    }

    void TextureView::lookAt(math::Vec2 pixel, math::Vec2 point)
    {
        const math::Vec2 center = pixel - (point - getSize() * 0.5f) * getScale() / m_zoom;

        m_center = glm::clamp(center, -getMargin(), m_pixels + getMargin());
        m_fittedSize.reset();
        requestRedraw();
    }
} //namespace vlx::ui
