#include "render_decal.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace vlx::engine
{
    float RenderDecal::getWidth() const
    {
        return std::max(math::length(math::Vec3(box[0])), math::length(math::Vec3(box[1])));
    }

    float RenderDecal::getStrength(const math::Mat4& projection, const math::Vec3& cameraPosition) const
    {
        constexpr float k_nearest = 0.001f;

        if(fadeScreenSize <= 0.0f)
            return strength;

        const math::Vec3 gap = math::max(math::max(bounds.min - cameraPosition, cameraPosition - bounds.max), math::Vec3(0.0f));
        const float shrinking = std::max(std::abs(projection[2][3]) * math::length(gap) + projection[3][3], k_nearest);
        const float screenSize = 0.5f * getWidth() * std::abs(projection[1][1]) / shrinking;

        return strength * std::clamp(screenSize / fadeScreenSize - 1.0f, 0.0f, 1.0f);
    }

    bool RenderDecal::isBelow(const RenderDecal& other) const
    {
        const auto getKey = [](const RenderDecal& decal)
        {
            return std::tuple(decal.sortOrder, decal.program.index, decal.age.has_value(), -decal.age.value_or(0.0f), decal.entity);
        };

        return getKey(*this) < getKey(other);
    }

    math::Vec2 RenderDecal::getAngleFade() const
    {
        constexpr float k_smallestAngle = 1.0f;
        constexpr float k_everyAngle = 180.0f;
        constexpr float k_softAngle = 20.0f;

        if(fadeAngle >= k_everyAngle)
            return {0.0f, 1.0f};

        const float gone = std::max(fadeAngle, k_smallestAngle);
        const float full = std::max(gone - k_softAngle, 0.5f * gone);
        const float cosGone = std::cos(math::radians(gone));
        const float scale = 1.0f / (std::cos(math::radians(full)) - cosGone);

        return {scale, -cosGone * scale};
    }
} //namespace vlx::engine
