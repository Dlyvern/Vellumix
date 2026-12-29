#ifndef VLX_UI_CANVAS_HPP
#define VLX_UI_CANVAS_HPP

#include "draw_data.hpp"
#include "layout.hpp"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace vlx::ui
{
    class Canvas
    {
    public:
        void clear();
        void setOrigin(math::Vec2 origin);

        void pushClip(math::Vec2 position, math::Vec2 size);
        void popClip();
        bool isVisible(math::Vec2 position, math::Vec2 size) const;

        void drawRect(math::Vec2 position, math::Vec2 size, Color color, float radius = 0.0f);
        void drawBorder(math::Vec2 position, math::Vec2 size, Color color, float thickness = 1.0f, float radius = 0.0f);
        void drawGradient(math::Vec2 position, math::Vec2 size, Color from, Color to, Direction direction);
        void drawLine(math::Vec2 from, math::Vec2 to, Color color, float thickness = 1.0f);
        void drawCurve(math::Vec2 from, math::Vec2 fromControl, math::Vec2 toControl, math::Vec2 to, Color color, float thickness = 1.0f);
        void drawTriangle(math::Vec2 a, math::Vec2 b, math::Vec2 c, Color color);
        void drawTexture(uint32_t textureIndex, math::Vec2 position, math::Vec2 size, float radius = 0.0f);
        void drawTexture(uint32_t textureIndex, math::Vec2 position, math::Vec2 size, const TextureLook& look);
        void drawBitmap(const Bitmap& bitmap, math::Vec2 position, math::Vec2 size, math::Vec2 uvMin, math::Vec2 uvMax, float radius = 0.0f);
        void drawBitmapCropped(const Bitmap& bitmap, math::Vec2 position, math::Vec2 size, float radius = 0.0f);
        void drawBitmapFitted(const Bitmap& bitmap, math::Vec2 position, math::Vec2 size, float radius = 0.0f);
        void drawText(const Font& font, math::Vec2 position, std::string_view text, Color color, float scale = 1.0f);

        const DrawData& getDrawData() const;

    private:
        struct Quad
        {
            math::Vec2 position{0.0f};
            math::Vec2 size{0.0f};
            math::Vec2 uvMin{0.0f};
            math::Vec2 uvMax{0.0f};
            Color color;
            std::optional<Color> endColor;
            Direction direction{Direction::Row};
            Shape shape;
            DrawSource source;
        };

        struct Clip
        {
            math::Vec2 min{0.0f};
            math::Vec2 max{0.0f};
        };

        static Shape makeShape(math::Vec2 size, float radius, float thickness);

        void addQuad(const Quad& quad);
        uint32_t findSource(const DrawSource& source);

        DrawData m_data;
        std::vector<Clip> m_clips;
        math::Vec2 m_origin{0.0f};
    };
} //namespace vlx::ui

#endif //VLX_UI_CANVAS_HPP
