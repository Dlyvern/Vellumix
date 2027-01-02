#ifndef VLX_ENGINE_DETAIL_LIMIT_HPP
#define VLX_ENGINE_DETAIL_LIMIT_HPP

#include "engine/camera.hpp"
#include "engine/detail_level.hpp"

#include "vellumix/math/math.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vlx::engine
{
    struct DetailLimit
    {
        math::Vec3 viewer{0.0f};
        float errorPerMetre{0.0f};
        float error{0.0f};

        static DetailLimit ofPixel(const Camera& camera, uint32_t pictureHeight)
        {
            const float height = static_cast<float>(std::max(pictureHeight, 1u));

            if(camera.getProjectionMode() == Camera::ProjectionMode::Orthographic)
                return {camera.getPosition(), 0.0f, camera.getOrthographicSize() / height};

            return {camera.getPosition(), 2.0f * std::tan(math::radians(camera.getFOV()) * 0.5f) / height, 0.0f};
        }

        DetailLimit at(DetailLevel level) const
        {
            constexpr float k_neverSimpler = -1.0f;

            if(level == DetailLevel::Full)
                return {viewer, 0.0f, k_neverSimpler};

            const float pixels = getAllowedPixels(level);
            return {viewer, errorPerMetre * pixels, error * pixels};
        }

        float getAllowedError(float distance) const { return error + errorPerMetre * distance; }
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_DETAIL_LIMIT_HPP
