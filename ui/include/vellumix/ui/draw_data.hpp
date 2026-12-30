#ifndef VLX_UI_DRAW_DATA_HPP
#define VLX_UI_DRAW_DATA_HPP

#include "color.hpp"

#include "vellumix/gpu/texture_tiling.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace vlx::ui
{
    class Bitmap;
    class Font;

    struct Shape
    {
        static constexpr float k_line = -1.0f;
        static constexpr float k_triangle = -2.0f;

        math::Vec2 halfSize{0.0f};
        float radius{0.0f};
        float thickness{0.0f};
    };

    struct DrawQuad
    {
        math::Vec2 min{0.0f};
        math::Vec2 max{0.0f};
        math::Vec2 uvMin{0.0f};
        math::Vec2 uvMax{0.0f};
        math::Vec2 center{0.0f};
        Shape shape;
        Color startColor;
        Color endColor;
        uint32_t gradientAxis{0};
        uint32_t source{0};
    };

    enum class TextureChannel : uint32_t
    {
        All,
        Red,
        Green,
        Blue,
        Alpha
    };

    struct TextureLook
    {
        TextureChannel channel{TextureChannel::All};
        uint32_t level{0};
        bool isNormal{false};
        gpu::TextureTiling tiling{gpu::TextureTiling::Repeat};
        uint32_t copies{1};

        bool operator==(const TextureLook&) const = default;
    };

    struct DrawSource
    {
        static constexpr uint32_t k_noTexture = 0xFFFFFFFF;

        const Font* font{nullptr};
        const Bitmap* bitmap{nullptr};
        uint32_t textureIndex{k_noTexture};
        std::optional<TextureLook> look;

        bool operator==(const DrawSource&) const = default;
    };

    struct DrawData
    {
        std::vector<DrawQuad> quads;
        std::vector<DrawSource> sources;
    };
} //namespace vlx::ui

#endif //VLX_UI_DRAW_DATA_HPP
