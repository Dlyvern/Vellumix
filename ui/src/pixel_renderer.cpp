#include "vellumix/ui/pixel_renderer.hpp"

#include "vellumix/ui/bitmap.hpp"
#include "vellumix/ui/font.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>

namespace vlx::ui
{
    namespace
    {
        template<typename Fetch>
        auto sampleLinear(math::Vec2 uv, uint32_t width, uint32_t height, const Fetch& fetch)
        {
            const math::Vec2 last(width - 1, height - 1);
            const math::Vec2 point = uv * math::Vec2(width, height) - 0.5f;
            const math::Vec2 corner = glm::floor(point);
            const math::Vec2 amount = point - corner;

            const auto at = [&](float x, float y)
            {
                const math::Vec2 texel = glm::clamp(corner + math::Vec2(x, y), math::Vec2(0.0f), last);
                return fetch(static_cast<size_t>(texel.y) * width + static_cast<size_t>(texel.x));
            };

            return glm::mix(glm::mix(at(0.0f, 0.0f), at(1.0f, 0.0f), amount.x), glm::mix(at(0.0f, 1.0f), at(1.0f, 1.0f), amount.x), amount.y);
        }
    } //namespace

    std::vector<uint32_t> PixelRenderer::render(const DrawData& drawData, math::Vec2 size, uint32_t width, uint32_t height, Color background)
    {
        m_width = width;
        m_height = height;
        m_scale = math::Vec2(width, height) / size;
        m_colors.assign(size_t(width) * height, toLinear(math::Vec3(toVector(background))));

        for(const DrawQuad& quad : drawData.quads)
            drawQuad(quad, drawData.sources[quad.source]);

        std::vector<uint32_t> pixels(m_colors.size());

        std::ranges::transform(m_colors, pixels.begin(), [](math::Vec3 color)
        {
            const math::Vec3 rounded = toSrgb(color) * 255.0f + 0.5f;
            return static_cast<uint32_t>(rounded.r) << 16 | static_cast<uint32_t>(rounded.g) << 8 | static_cast<uint32_t>(rounded.b);
        });

        return pixels;
    }

    void PixelRenderer::drawQuad(const DrawQuad& quad, const DrawSource& source)
    {
        if(source.textureIndex != DrawSource::k_noTexture)
            return;

        const math::Vec2 first = glm::max(glm::ceil(quad.min * m_scale - 0.5f), math::Vec2(0.0f));
        const math::Vec2 end = glm::min(glm::ceil(quad.max * m_scale - 0.5f), math::Vec2(m_width, m_height));
        const math::Vec2 size = quad.max - quad.min;
        const math::Vec4 startColor = toVector(quad.startColor);
        const math::Vec4 endColor = toVector(quad.endColor);
        const math::Vec3 linearColor = toLinear(math::Vec3(startColor));
        const bool isGradient = quad.startColor != quad.endColor;
        const bool hasSource = source.font || source.bitmap;
        const float pixelSize = 1.0f / m_scale.x;

        for(float y = first.y; y < end.y; ++y)
        {
            for(float x = first.x; x < end.x; ++x)
            {
                const math::Vec2 position = (math::Vec2(x, y) + 0.5f) / m_scale;
                const math::Vec2 amount = (position - quad.min) / size;
                const math::Vec2 uv = glm::mix(quad.uvMin, quad.uvMax, amount);

                math::Vec4 color(linearColor, startColor.a);

                if(isGradient)
                {
                    const math::Vec4 mixed = glm::mix(startColor, endColor, amount[static_cast<int>(quad.gradientAxis)]);
                    color = math::Vec4(toLinear(math::Vec3(mixed)), mixed.a);
                }

                color.a *= getShapeCoverage(quad, position - quad.center, uv, pixelSize);

                if(color.a <= 0.0f)
                    continue;

                if(hasSource)
                    color *= sampleSource(source, uv);

                math::Vec3& target = m_colors[static_cast<size_t>(y) * m_width + static_cast<size_t>(x)];
                target = glm::mix(target, math::Vec3(color), color.a);
            }
        }
    }

    math::Vec4 PixelRenderer::toVector(Color color)
    {
        return math::Vec4(color.r, color.g, color.b, color.a) / 255.0f;
    }

    math::Vec3 PixelRenderer::toLinear(math::Vec3 color)
    {
        return glm::mix(color / 12.92f, glm::pow((color + 0.055f) / 1.055f, math::Vec3(2.4f)), glm::step(math::Vec3(0.04045f), color));
    }

    math::Vec3 PixelRenderer::toSrgb(math::Vec3 color)
    {
        return glm::mix(color * 12.92f, 1.055f * glm::pow(color, math::Vec3(1.0f / 2.4f)) - 0.055f, glm::step(math::Vec3(0.0031308f), color));
    }

    math::Vec4 PixelRenderer::sampleSource(const DrawSource& source, math::Vec2 uv)
    {
        if(source.font)
        {
            const std::vector<uint8_t>& pixels = source.font->getAtlasPixels();

            const float coverage = sampleLinear(uv, source.font->getAtlasWidth(), source.font->getAtlasHeight(), [&pixels](size_t index)
            {
                return static_cast<float>(pixels[index]) / 255.0f;
            });

            return {1.0f, 1.0f, 1.0f, coverage};
        }

        const std::vector<uint8_t>& pixels = source.bitmap->getPixels();

        return sampleLinear(uv, source.bitmap->getWidth(), source.bitmap->getHeight(), [&pixels](size_t index)
        {
            const uint8_t* pixel = pixels.data() + index * 4;
            const math::Vec4 color = toVector({pixel[0], pixel[1], pixel[2], pixel[3]});
            return math::Vec4(toLinear(math::Vec3(color)), color.a);
        });
    }

    float PixelRenderer::getCoverage(float pixels)
    {
        return std::clamp(0.5f - pixels, 0.0f, 1.0f);
    }

    float PixelRenderer::getShapeCoverage(const DrawQuad& quad, math::Vec2 point, math::Vec2 uv, float pixelSize)
    {
        const Shape& shape = quad.shape;

        if(shape.thickness == Shape::k_triangle)
            return getCoverage(getTriangleDistance(point, shape.halfSize, uv) / pixelSize);

        if(shape.thickness < 0.0f)
            return getCoverage(getLineDistance(point, shape.halfSize, shape.radius) / pixelSize);

        if(shape.halfSize.x <= 0.0f)
            return 1.0f;

        const float edge = getBoxDistance(point, shape.halfSize, shape.radius);
        const float coverage = getCoverage(edge / pixelSize);

        if(shape.thickness == 0.0f)
            return coverage;

        return coverage * (1.0f - getCoverage((edge + shape.thickness) / pixelSize));
    }

    float PixelRenderer::getBoxDistance(math::Vec2 point, math::Vec2 halfSize, float radius)
    {
        const math::Vec2 corner = glm::abs(point) - halfSize + radius;
        return glm::length(glm::max(corner, math::Vec2(0.0f))) + std::min(std::max(corner.x, corner.y), 0.0f) - radius;
    }

    float PixelRenderer::getLineDistance(math::Vec2 point, math::Vec2 halfLine, float radius)
    {
        const float along = glm::dot(point, halfLine) / std::max(glm::dot(halfLine, halfLine), 0.0001f);
        return glm::length(point - halfLine * std::clamp(along, -1.0f, 1.0f)) - radius;
    }

    float PixelRenderer::getTriangleDistance(math::Vec2 point, math::Vec2 a, math::Vec2 b)
    {
        const std::array corners{a, b, -a - b};

        const auto cross = [](math::Vec2 from, math::Vec2 to)
        {
            return from.x * to.y - from.y * to.x;
        };

        const float side = glm::sign(cross(b - a, corners[2] - a));
        float distance = std::numeric_limits<float>::max();
        bool isInside = true;

        for(size_t i = 0; i < corners.size(); ++i)
        {
            const math::Vec2 from = corners[i];
            const math::Vec2 to = corners[(i + 1) % corners.size()];

            distance = std::min(distance, getLineDistance(point - (from + to) * 0.5f, (to - from) * 0.5f, 0.0f));
            isInside = isInside && cross(to - from, point - from) * side > 0.0f;
        }

        return isInside ? -distance : distance;
    }
} //namespace vlx::ui
