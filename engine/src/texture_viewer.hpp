#ifndef VLX_ENGINE_TEXTURE_VIEWER_HPP
#define VLX_ENGINE_TEXTURE_VIEWER_HPP

#include "engine/camera.hpp"

#include "vellumix/gpu/texture.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/frustum.hpp"
#include "vellumix/math/math.hpp"

#include <chrono>

namespace vlx::engine
{
    class TextureViewer
    {
    public:
        void update(const Camera& camera, gpu::Extent2D picture, float textureBias);

        float getDistance(const math::AABB& bounds) const;
        float getMetresPerPixel(float distance) const;
        bool sees(const math::AABB& bounds) const;

    private:
        using Clock = std::chrono::steady_clock;

        void updateLookahead(const math::Vec3& position);

        math::Vec3 m_position{0.0f};
        math::Frustum m_frustum;
        float m_pixelSize{0.0f};
        float m_lookahead{0.0f};
        bool m_isOrthographic{false};
        Clock::time_point m_lastUpdate;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TEXTURE_VIEWER_HPP
