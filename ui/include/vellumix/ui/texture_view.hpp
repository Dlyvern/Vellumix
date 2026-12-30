#ifndef VLX_UI_TEXTURE_VIEW_HPP
#define VLX_UI_TEXTURE_VIEW_HPP

#include "draw_data.hpp"
#include "widget.hpp"

#include <cstdint>
#include <optional>

namespace vlx::ui
{
    class TextureView : public Widget
    {
    public:
        void setTexture(uint32_t textureIndex, math::Vec2 pixels);
        void clear();
        void setLook(const TextureLook& look);
        void showAll();

        const TextureLook& getLook() const;
        float getZoom() const;
        math::Vec2 toPixel(math::Vec2 point) const;

    protected:
        void onLayout() override;
        void onDraw(Canvas& canvas) override;
        bool onScroll(math::Vec2 position, float delta) override;
        void onMousePress(math::Vec2 position) override;
        void onMouseMove(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;

        bool acceptsFocus() const override;
        bool acceptsTabFocus() const override;

    private:
        float getScale() const;
        float getFittingZoom() const;
        math::Vec2 getMargin() const;
        void lookAt(math::Vec2 pixel, math::Vec2 point);

        std::optional<uint32_t> m_texture;
        math::Vec2 m_pixels{0.0f};
        TextureLook m_look;
        math::Vec2 m_center{0.0f};
        float m_zoom{1.0f};
        std::optional<math::Vec2> m_grab;
        std::optional<math::Vec2> m_fittedSize;
    };
} //namespace vlx::ui

#endif //VLX_UI_TEXTURE_VIEW_HPP
