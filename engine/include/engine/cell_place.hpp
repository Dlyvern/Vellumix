#ifndef VLX_ENGINE_CELL_PLACE_HPP
#define VLX_ENGINE_CELL_PLACE_HPP

#include "vellumix/math/math.hpp"

#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::engine
{
    struct CellPlace
    {
        static constexpr float k_size = 128.0f;

        int32_t x{0};
        int32_t z{0};

        static std::optional<CellPlace> find(const math::Vec3& position);
        static std::optional<CellPlace> fromName(std::string_view name);

        std::string getName() const;
        math::Vec2 getCorner() const;
        float getDistance(const math::Vec3& position) const;

        auto operator<=>(const CellPlace&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_CELL_PLACE_HPP
