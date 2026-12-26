#ifndef VLX_UI_PIXEL_RENDERER_HPP
#define VLX_UI_PIXEL_RENDERER_HPP

#include "color.hpp"
#include "draw_data.hpp"

#include "vellumix/math/math.hpp"

#include <cstdint>
#include <vector>

namespace vlx::ui
{
    class PixelRenderer
    {
    public:
        std::vector<uint32_t> render(const DrawData& drawData, math::Vec2 size, uint32_t width, uint32_t height, Color background);

    private:
        static math::Vec4 toVector(Color color);
        static math::Vec3 toLinear(math::Vec3 color);
        static math::Vec3 toSrgb(math::Vec3 color);

        static math::Vec4 sampleSource(const DrawSource& source, math::Vec2 uv);
        static float getCoverage(float pixels);
        static float getShapeCoverage(const DrawQuad& quad, math::Vec2 point, math::Vec2 uv, float pixelSize);
        static float getBoxDistance(math::Vec2 point, math::Vec2 halfSize, float radius);
        static float getLineDistance(math::Vec2 point, math::Vec2 halfLine, float radius);
        static float getTriangleDistance(math::Vec2 point, math::Vec2 a, math::Vec2 b);

        void drawQuad(const DrawQuad& quad, const DrawSource& source);

        std::vector<math::Vec3> m_colors;
        math::Vec2 m_scale{1.0f};
        uint32_t m_width{0};
        uint32_t m_height{0};
    };
} //namespace vlx::ui

#endif //VLX_UI_PIXEL_RENDERER_HPP
