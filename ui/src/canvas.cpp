#include "vellumix/ui/canvas.hpp"

#include "utf8.hpp"

#include "vellumix/ui/bitmap.hpp"
#include "vellumix/ui/font.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_smoothing = 1.0f;

        uint8_t mix(uint8_t from, uint8_t to, float amount)
        {
            return static_cast<uint8_t>(std::lround(from + (to - from) * amount));
        }

        Color mix(Color from, Color to, float amount)
        {
            return {mix(from.r, to.r, amount), mix(from.g, to.g, amount), mix(from.b, to.b, amount), mix(from.a, to.a, amount)};
        }
    } //namespace

    void Canvas::clear()
    {
        m_data.quads.clear();
        m_data.sources.clear();
        m_clips.clear();
        m_origin = {};
    }

    void Canvas::setOrigin(math::Vec2 origin)
    {
        m_origin = origin;
    }

    void Canvas::pushClip(math::Vec2 position, math::Vec2 size)
    {
        Clip clip{m_origin + position, m_origin + position + size};

        if(!m_clips.empty())
        {
            clip.min = glm::max(clip.min, m_clips.back().min);
            clip.max = glm::min(clip.max, m_clips.back().max);
        }

        m_clips.push_back(clip);
    }

    void Canvas::popClip()
    {
        if(!m_clips.empty())
            m_clips.pop_back();
    }

    bool Canvas::isVisible(math::Vec2 position, math::Vec2 size) const
    {
        if(m_clips.empty())
            return true;

        const Clip& clip = m_clips.back();
        const math::Vec2 min = m_origin + position;
        const math::Vec2 max = min + size;

        return min.x <= clip.max.x && min.y <= clip.max.y && max.x >= clip.min.x && max.y >= clip.min.y;
    }

    void Canvas::drawRect(math::Vec2 position, math::Vec2 size, Color color, float radius)
    {
        addQuad({.position = position, .size = size, .color = color, .shape = makeShape(size, radius, 0.0f)});
    }

    void Canvas::drawBorder(math::Vec2 position, math::Vec2 size, Color color, float thickness, float radius)
    {
        if(thickness > 0.0f)
            addQuad({.position = position, .size = size, .color = color, .shape = makeShape(size, radius, thickness)});
    }

    void Canvas::drawGradient(math::Vec2 position, math::Vec2 size, Color from, Color to, Direction direction)
    {
        addQuad({.position = position, .size = size, .color = from, .endColor = to, .direction = direction});
    }

    void Canvas::drawLine(math::Vec2 from, math::Vec2 to, Color color, float thickness)
    {
        if(thickness <= 0.0f)
            return;

        const float radius = thickness * 0.5f;
        const math::Vec2 margin(radius + k_smoothing);
        const math::Vec2 min = glm::min(from, to) - margin;
        const math::Vec2 max = glm::max(from, to) + margin;

        addQuad({.position = min, .size = max - min, .color = color, .shape = {(to - from) * 0.5f, radius, Shape::k_line}});
    }

    void Canvas::drawCurve(math::Vec2 from, math::Vec2 fromControl, math::Vec2 toControl, math::Vec2 to, Color color, float thickness)
    {
        constexpr float k_pieceLength = 8.0f;
        constexpr float k_minPieces = 8.0f;
        constexpr float k_maxPieces = 48.0f;

        const float length = glm::distance(from, fromControl) + glm::distance(fromControl, toControl) + glm::distance(toControl, to);
        const int pieces = static_cast<int>(std::clamp(length / k_pieceLength, k_minPieces, k_maxPieces));
        math::Vec2 start = from;

        for(int i = 1; i <= pieces; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(pieces);
            const float rest = 1.0f - t;
            const math::Vec2 end = from * (rest * rest * rest) + fromControl * (3.0f * rest * rest * t) + toControl * (3.0f * rest * t * t) + to * (t * t * t);

            drawLine(start, end, color, thickness);
            start = end;
        }
    }

    void Canvas::drawTriangle(math::Vec2 a, math::Vec2 b, math::Vec2 c, Color color)
    {
        const math::Vec2 ab = b - a;
        const math::Vec2 ac = c - a;

        if(ab.x * ac.y == ab.y * ac.x)
            return;

        const math::Vec2 center = (a + b + c) / 3.0f;
        const math::Vec2 first = a - center;
        const math::Vec2 second = b - center;
        const math::Vec2 reach = glm::max(glm::max(glm::abs(first), glm::abs(second)), glm::abs(c - center)) + k_smoothing;

        addQuad({.position = center - reach, .size = reach * 2.0f, .uvMin = second, .uvMax = second, .color = color, .shape = {first, 0.0f, Shape::k_triangle}});
    }

    void Canvas::drawTexture(uint32_t textureIndex, math::Vec2 position, math::Vec2 size, float radius)
    {
        if(textureIndex == DrawSource::k_noTexture)
            return;

        addQuad({.position = position, .size = size, .uvMax = math::Vec2(1.0f), .shape = makeShape(size, radius, 0.0f), .source = {.textureIndex = textureIndex}});
    }

    void Canvas::drawTexture(uint32_t textureIndex, math::Vec2 position, math::Vec2 size, const TextureLook& look)
    {
        if(textureIndex == DrawSource::k_noTexture)
            return;

        const math::Vec2 around((static_cast<float>(look.copies) - 1.0f) * 0.5f);
        addQuad({.position = position, .size = size, .uvMin = -around, .uvMax = around + 1.0f, .source = {.textureIndex = textureIndex, .look = look}});
    }

    void Canvas::drawBitmap(const Bitmap& bitmap, math::Vec2 position, math::Vec2 size, math::Vec2 uvMin, math::Vec2 uvMax, float radius)
    {
        addQuad({.position = position, .size = size, .uvMin = uvMin, .uvMax = uvMax, .shape = makeShape(size, radius, 0.0f), .source = {.bitmap = &bitmap}});
    }

    void Canvas::drawBitmapCropped(const Bitmap& bitmap, math::Vec2 position, math::Vec2 size, float radius)
    {
        if(size.x <= 0.0f || size.y <= 0.0f)
            return;

        const float bitmapAspect = static_cast<float>(bitmap.getWidth()) / static_cast<float>(bitmap.getHeight());
        const float aspect = size.x / size.y;

        math::Vec2 visible(1.0f);

        if(bitmapAspect > aspect)
            visible.x = aspect / bitmapAspect;
        else
            visible.y = bitmapAspect / aspect;

        const math::Vec2 uvMin = (math::Vec2(1.0f) - visible) * 0.5f;
        drawBitmap(bitmap, position, size, uvMin, uvMin + visible, radius);
    }

    void Canvas::drawBitmapFitted(const Bitmap& bitmap, math::Vec2 position, math::Vec2 size, float radius)
    {
        const math::Vec2 pixels(bitmap.getWidth(), bitmap.getHeight());
        const math::Vec2 fitted = glm::max(pixels * std::min(size.x / pixels.x, size.y / pixels.y), math::Vec2(1.0f));

        drawBitmap(bitmap, position + (size - fitted) * 0.5f, fitted, math::Vec2(0.0f), math::Vec2(1.0f), radius);
    }

    void Canvas::drawText(const Font& font, math::Vec2 position, std::string_view text, Color color, float scale)
    {
        const auto snap = [pixels = font.getScale()](float value)
        {
            return std::round(value * pixels) / pixels;
        };

        const bool isScaled = scale != 1.0f;
        const float left = m_origin.x + position.x;
        float x = left;
        float top = m_origin.y + position.y;

        while(!text.empty())
        {
            const char32_t character = takeCharacter(text);

            if(character == U'\n')
            {
                x = left;
                top += font.getLineHeight() * scale;
                continue;
            }

            const Glyph& glyph = font.getGlyph(character);
            const math::Vec2 corner = math::Vec2(isScaled ? x : snap(x), snap(top + font.getAscent() * scale)) + glyph.offset * scale;

            addQuad({.position = corner - m_origin, .size = glyph.size * scale, .uvMin = glyph.uvMin, .uvMax = glyph.uvMax, .color = color, .source = {.font = &font}});
            x += glyph.advance * scale;
        }
    }

    const DrawData& Canvas::getDrawData() const
    {
        return m_data;
    }

    Shape Canvas::makeShape(math::Vec2 size, float radius, float thickness)
    {
        const math::Vec2 halfSize = size * 0.5f;
        const float maxRadius = std::max(std::min(halfSize.x, halfSize.y), 0.0f);
        return {halfSize, std::clamp(radius, 0.0f, maxRadius), thickness};
    }

    void Canvas::addQuad(const Quad& quad)
    {
        const Color endColor = quad.endColor.value_or(quad.color);

        if(quad.size.x <= 0.0f || quad.size.y <= 0.0f || (quad.color.a == 0 && endColor.a == 0))
            return;

        const math::Vec2 start = m_origin + quad.position;
        math::Vec2 min = start;
        math::Vec2 max = start + quad.size;

        if(!m_clips.empty())
        {
            min = glm::max(min, m_clips.back().min);
            max = glm::min(max, m_clips.back().max);

            if(min.x >= max.x || min.y >= max.y)
                return;
        }

        const math::Vec2 uvPerUnit = (quad.uvMax - quad.uvMin) / quad.size;

        DrawQuad& added = m_data.quads.emplace_back();
        added.min = min;
        added.max = max;
        added.uvMin = quad.uvMin + (min - start) * uvPerUnit;
        added.uvMax = quad.uvMin + (max - start) * uvPerUnit;
        added.center = start + quad.size * 0.5f;
        added.shape = quad.shape;
        added.startColor = quad.color;
        added.endColor = endColor;
        added.source = findSource(quad.source);

        if(!quad.endColor)
            return;

        const int axis = quad.direction == Direction::Row ? 0 : 1;
        added.gradientAxis = static_cast<uint32_t>(axis);
        added.startColor = mix(quad.color, endColor, (min[axis] - start[axis]) / quad.size[axis]);
        added.endColor = mix(quad.color, endColor, (max[axis] - start[axis]) / quad.size[axis]);
    }

    uint32_t Canvas::findSource(const DrawSource& source)
    {
        const auto found = std::ranges::find(m_data.sources, source);

        if(found == m_data.sources.end())
        {
            m_data.sources.push_back(source);
            return static_cast<uint32_t>(m_data.sources.size() - 1);
        }

        return static_cast<uint32_t>(found - m_data.sources.begin());
    }
} //namespace vlx::ui
