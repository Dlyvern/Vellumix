#include "world_picture.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace vlx::editor
{
    using engine::CellPlace;
    using engine::MapTile;

    static constexpr int32_t k_largestSide = 1024;

    uint32_t WorldPicture::findSide(size_t cellCount)
    {
        constexpr size_t k_fewCells = 64;
        constexpr size_t k_manyCells = 256;
        constexpr uint32_t k_finestSide = 64;

        if(cellCount <= k_fewCells)
            return k_finestSide;

        return cellCount <= k_manyCells ? k_finestSide / 2 : MapTile::k_savedSide;
    }

    WorldPicture::WorldPicture(const MapTiles& tiles, ui::Color low, ui::Color high)
    {
        constexpr int32_t k_finestSide = 64;
        constexpr size_t k_channels = 4;

        if(tiles.empty())
            return;

        const Area area = findArea(tiles);
        const int32_t columns = area.last.x - area.first.x + 1;
        const int32_t rows = area.last.z - area.first.z + 1;
        const int32_t fitting = k_largestSide / std::max(columns, rows);
        const uint32_t side = std::bit_floor(static_cast<uint32_t>(std::clamp(fitting, 1, k_finestSide)));
        const uint32_t width = static_cast<uint32_t>(columns) * side;
        const uint32_t height = static_cast<uint32_t>(rows) * side;

        std::vector<std::optional<float>> heights(static_cast<size_t>(width) * height);
        float lowest = std::numeric_limits<float>::max();
        float highest = std::numeric_limits<float>::lowest();

        for(const auto& [place, tile] : tiles)
        {
            if(place.x < area.first.x || place.x > area.last.x || place.z < area.first.z || place.z > area.last.z)
                continue;

            const uint32_t left = static_cast<uint32_t>(place.x - area.first.x) * side;
            const uint32_t top = static_cast<uint32_t>(place.z - area.first.z) * side;

            for(uint32_t z = 0; z < side; ++z)
            {
                for(uint32_t x = 0; x < side; ++x)
                {
                    const std::optional<float> found = findHeight(tile, x, z, side);

                    if(!found)
                        continue;

                    heights[static_cast<size_t>(top + z) * width + left + x] = found;
                    lowest = std::min(lowest, *found);
                    highest = std::max(highest, *found);
                }
            }
        }

        const float range = std::max(highest - lowest, 1.0f);
        std::vector<uint8_t> pixels(heights.size() * k_channels);

        const auto mix = [](uint8_t from, uint8_t to, float share)
        {
            return static_cast<uint8_t>(std::lround(static_cast<float>(from) + (static_cast<float>(to) - static_cast<float>(from)) * share));
        };

        for(size_t i = 0; i < heights.size(); ++i)
        {
            const float share = heights[i] ? std::sqrt((*heights[i] - lowest) / range) : 0.0f;
            uint8_t* pixel = &pixels[i * k_channels];
            pixel[0] = mix(low.r, high.r, share);
            pixel[1] = mix(low.g, high.g, share);
            pixel[2] = mix(low.b, high.b, share);
            pixel[3] = heights[i] ? 255 : 0;
        }

        m_bitmap = ui::Bitmap::create(width, height, std::move(pixels));
        m_corner = area.first.getCorner();
        m_size = math::Vec2(columns, rows) * CellPlace::k_size;
    }

    const ui::Bitmap* WorldPicture::getBitmap() const
    {
        return m_bitmap.get();
    }

    const math::Vec2& WorldPicture::getCorner() const
    {
        return m_corner;
    }

    const math::Vec2& WorldPicture::getSize() const
    {
        return m_size;
    }

    WorldPicture::Area WorldPicture::findArea(const MapTiles& tiles)
    {
        std::vector<int32_t> columns;
        std::vector<int32_t> rows;

        for(const auto& [place, tile] : tiles)
        {
            columns.push_back(place.x);
            rows.push_back(place.z);
        }

        const auto findRange = [](std::vector<int32_t>& numbers)
        {
            std::ranges::sort(numbers);
            const int32_t middle = numbers[numbers.size() / 2];
            const int32_t first = std::max(numbers.front(), middle - k_largestSide / 2);
            const int32_t last = std::min(numbers.back(), middle + k_largestSide / 2 - 1);
            return std::pair(first, last);
        };

        const auto [left, right] = findRange(columns);
        const auto [top, bottom] = findRange(rows);
        return {{left, top}, {right, bottom}};
    }

    std::optional<float> WorldPicture::findHeight(const MapTile& tile, uint32_t x, uint32_t z, uint32_t side)
    {
        const uint32_t tileSide = tile.getSide();
        const uint32_t firstX = x * tileSide / side;
        const uint32_t firstZ = z * tileSide / side;
        const uint32_t lastX = std::max((x + 1) * tileSide / side, firstX + 1);
        const uint32_t lastZ = std::max((z + 1) * tileSide / side, firstZ + 1);
        std::optional<float> highest;

        for(uint32_t tileZ = firstZ; tileZ < lastZ; ++tileZ)
        {
            for(uint32_t tileX = firstX; tileX < lastX; ++tileX)
                highest = std::max(highest, tile.getHeight(tileX, tileZ));
        }

        return highest;
    }
} //namespace vlx::editor
