#include "engine/map_tile.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vlx::engine
{
    static constexpr std::string_view k_digits = "0123456789abcdef";

    MapTile::MapTile(const CellPlace& place, uint32_t side) : m_place(place), m_side(side), m_heights(static_cast<size_t>(side) * side)
    {

    }

    MapTile MapTile::fromText(const CellPlace& place, std::string_view text, const math::AABB& bounds)
    {
        MapTile tile(place);

        if(text.size() != tile.m_heights.size())
            return tile;

        const float step = (bounds.max.y - bounds.min.y) / static_cast<float>(k_digits.size() - 2);

        for(size_t i = 0; i < text.size(); ++i)
        {
            const size_t digit = k_digits.find(text[i]);

            if(digit != 0 && digit != std::string_view::npos)
                tile.m_heights[i] = bounds.min.y + step * static_cast<float>(digit - 1);
        }

        return tile;
    }

    void MapTile::add(const math::AABB& box)
    {
        const math::Vec2 size(box.max.x - box.min.x, box.max.z - box.min.z);
        const bool coversCells = std::min(size.x, size.y) > CellPlace::k_size;

        if(coversCells || !std::isfinite(size.x + size.y + box.min.x + box.min.z + box.max.y))
            return;

        const float scale = static_cast<float>(m_side) / CellPlace::k_size;
        const float last = static_cast<float>(m_side) - 1.0f;
        const math::Vec2 corner = m_place.getCorner();
        const math::Vec2 from = glm::floor((math::Vec2(box.min.x, box.min.z) - corner) * scale);
        const math::Vec2 to = glm::max(glm::ceil((math::Vec2(box.max.x, box.max.z) - corner) * scale) - 1.0f, from);

        if(from.x > last || from.y > last || to.x < 0.0f || to.y < 0.0f)
            return;

        const auto firstX = static_cast<uint32_t>(std::max(from.x, 0.0f));
        const auto firstZ = static_cast<uint32_t>(std::max(from.y, 0.0f));
        const auto lastX = static_cast<uint32_t>(std::min(to.x, last));
        const auto lastZ = static_cast<uint32_t>(std::min(to.y, last));

        for(uint32_t z = firstZ; z <= lastZ; ++z)
        {
            for(uint32_t x = firstX; x <= lastX; ++x)
            {
                std::optional<float>& height = m_heights[static_cast<size_t>(z) * m_side + x];
                height = std::max(height.value_or(box.max.y), box.max.y);
            }
        }
    }

    std::string MapTile::toText(const math::AABB& bounds) const
    {
        if(std::ranges::none_of(m_heights, [](const std::optional<float>& height) { return height.has_value(); }))
            return {};

        const float steps = static_cast<float>(k_digits.size() - 2);
        const float range = bounds.max.y - bounds.min.y;
        std::string text;
        text.reserve(m_heights.size());

        for(const std::optional<float>& height : m_heights)
        {
            const float share = height && range > 0.0f ? std::clamp((*height - bounds.min.y) / range, 0.0f, 1.0f) : 0.0f;
            text += height ? k_digits[1 + static_cast<size_t>(std::lround(share * steps))] : k_digits[0];
        }

        return text;
    }

    uint32_t MapTile::getSide() const
    {
        return m_side;
    }

    std::optional<float> MapTile::getHeight(uint32_t x, uint32_t z) const
    {
        return m_heights[static_cast<size_t>(z) * m_side + x];
    }
} //namespace vlx::engine
