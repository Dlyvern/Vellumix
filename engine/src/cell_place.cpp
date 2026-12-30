#include "engine/cell_place.hpp"

#include <charconv>
#include <cmath>
#include <format>
#include <system_error>

namespace vlx::engine
{
    std::optional<CellPlace> CellPlace::find(const math::Vec3& position)
    {
        constexpr float k_farthest = 1'000'000.0f;

        const float x = std::floor(position.x / k_size + 0.5f);
        const float z = std::floor(position.z / k_size + 0.5f);
        const bool isInGrid = std::abs(x) <= k_farthest && std::abs(z) <= k_farthest;

        return isInGrid ? std::optional(CellPlace{static_cast<int32_t>(x), static_cast<int32_t>(z)}) : std::nullopt;
    }

    std::optional<CellPlace> CellPlace::fromName(std::string_view name)
    {
        const char* end = name.data() + name.size();
        CellPlace place;
        const auto [separator, firstError] = std::from_chars(name.data(), end, place.x);

        if(firstError != std::errc{} || separator == end || *separator != '_')
            return std::nullopt;

        const auto [last, secondError] = std::from_chars(separator + 1, end, place.z);
        return secondError == std::errc{} && last == end ? std::optional(place) : std::nullopt;
    }

    std::string CellPlace::getName() const
    {
        return std::format("{}_{}", x, z);
    }

    math::Vec2 CellPlace::getCorner() const
    {
        return (math::Vec2(x, z) - 0.5f) * k_size;
    }

    float CellPlace::getDistance(const math::Vec3& position) const
    {
        const math::Vec2 point(position.x, position.z);
        const math::Vec2 corner = getCorner();
        return glm::length(point - glm::clamp(point, corner, corner + k_size));
    }
} //namespace vlx::engine
