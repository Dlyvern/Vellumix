#include "surface_depths.hpp"

#include <cmath>

namespace vlx::editor
{
    static constexpr int k_middle = SurfaceDepths::k_perLine / 2;

    static math::Vec3 findPlace(const SurfaceDepths::View& view, math::Vec2 offset, float depth)
    {
        const math::Vec2 place = (view.pixel + 0.5f + offset) / view.size * 2.0f - 1.0f;
        const math::Vec4 world = view.clipToWorld * math::Vec4(place, depth, 1.0f);
        return math::Vec3(world) / world.w;
    }

    static math::Vec3 findStep(const SurfaceDepths::View& view, const SurfaceDepths::Line& line, math::Vec2 direction)
    {
        const float depth = line[k_middle];
        const float before = line[k_middle - 1];
        const float after = line[k_middle + 1];
        const float bendBefore = std::abs(2.0f * before - line[k_middle - 2] - depth);
        const float bendAfter = std::abs(2.0f * after - line[k_middle + 2] - depth);
        const math::Vec2 step = direction * static_cast<float>(SurfaceDepths::k_spacing);
        const math::Vec3 place = findPlace(view, {}, depth);

        if(bendBefore < bendAfter)
            return place - findPlace(view, -step, before);

        return findPlace(view, step, after) - place;
    }

    std::optional<SurfacePoint> SurfaceDepths::findSurface(const View& view) const
    {
        if(across[k_middle] >= k_nothing)
            return std::nullopt;

        const math::Vec3 normal = math::cross(findStep(view, down, {0.0f, 1.0f}), findStep(view, across, {1.0f, 0.0f}));
        const float length = math::length(normal);

        if(!(length > 0.0f) || !std::isfinite(length))
            return std::nullopt;

        return SurfacePoint{view.cameraPosition + findPlace(view, {}, across[k_middle]), normal / length};
    }
} //namespace vlx::editor
