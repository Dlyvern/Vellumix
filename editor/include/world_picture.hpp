#ifndef VLX_EDITOR_WORLD_PICTURE_HPP
#define VLX_EDITOR_WORLD_PICTURE_HPP

#include "world_shapes.hpp"

#include "engine/map_tile.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/bitmap.hpp"
#include "vellumix/ui/color.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace vlx::editor
{
    class WorldPicture
    {
    public:
        static uint32_t findSide(size_t cellCount);

        WorldPicture() = default;
        WorldPicture(const MapTiles& tiles, ui::Color low, ui::Color high);

        const ui::Bitmap* getBitmap() const;
        const math::Vec2& getCorner() const;
        const math::Vec2& getSize() const;

    private:
        struct Area
        {
            engine::CellPlace first;
            engine::CellPlace last;
        };

        static Area findArea(const MapTiles& tiles);
        static std::optional<float> findHeight(const engine::MapTile& tile, uint32_t x, uint32_t z, uint32_t side);

        std::unique_ptr<ui::Bitmap> m_bitmap;
        math::Vec2 m_corner{0.0f};
        math::Vec2 m_size{0.0f};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_WORLD_PICTURE_HPP
