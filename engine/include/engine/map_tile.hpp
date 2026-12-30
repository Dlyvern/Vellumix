#ifndef VLX_ENGINE_MAP_TILE_HPP
#define VLX_ENGINE_MAP_TILE_HPP

#include "engine/cell_place.hpp"

#include "vellumix/math/aabb.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::engine
{
    class MapTile
    {
    public:
        static constexpr uint32_t k_savedSide = 16;

        explicit MapTile(const CellPlace& place, uint32_t side = k_savedSide);
        static MapTile fromText(const CellPlace& place, std::string_view text, const math::AABB& bounds);

        void add(const math::AABB& box);
        std::string toText(const math::AABB& bounds) const;

        uint32_t getSide() const;
        std::optional<float> getHeight(uint32_t x, uint32_t z) const;

        bool operator==(const MapTile&) const = default;

    private:
        CellPlace m_place;
        uint32_t m_side{0};
        std::vector<std::optional<float>> m_heights;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MAP_TILE_HPP
