#ifndef VLX_EDITOR_SURFACE_DEPTHS_HPP
#define VLX_EDITOR_SURFACE_DEPTHS_HPP

#include "vellumix/math/math.hpp"

#include <array>
#include <optional>

namespace vlx::editor
{
    struct SurfacePoint
    {
        math::Vec3 position{0.0f};
        math::Vec3 normal{0.0f, 1.0f, 0.0f};

        bool operator==(const SurfacePoint&) const = default;
    };

    struct SurfaceDepths
    {
        static constexpr int k_perLine = 5;
        static constexpr int k_spacing = 4;
        static constexpr float k_nothing = 1.0f;

        using Line = std::array<float, k_perLine>;

        struct View
        {
            math::Mat4 clipToWorld{1.0f};
            math::Vec3 cameraPosition{0.0f};
            math::Vec2 size{1.0f};
            math::Vec2 pixel{0.0f};
        };

        Line across{};
        Line down{};

        std::optional<SurfacePoint> findSurface(const View& view) const;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SURFACE_DEPTHS_HPP
