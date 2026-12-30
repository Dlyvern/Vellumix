#include "texture_viewer.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::engine
{
    void TextureViewer::update(const Camera& camera, gpu::Extent2D picture, float textureBias)
    {
        const float height = static_cast<float>(std::max(picture.height, 1u));
        const float sharpness = std::exp2(textureBias);

        updateLookahead(camera.getPosition());

        m_position = camera.getPosition();
        m_frustum = math::makeFrustum(camera.getProjectionMatrix() * camera.getViewMatrix());
        m_isOrthographic = camera.getProjectionMode() == Camera::ProjectionMode::Orthographic;

        if(m_isOrthographic)
        {
            m_pixelSize = camera.getOrthographicSize() / height * sharpness;
            return;
        }

        const float slope = std::tan(math::radians(camera.getFOV()) * 0.5f);
        const float aspect = camera.getAspect();
        const float cornerShare = 1.0f / (1.0f + slope * slope * (1.0f + aspect * aspect));

        m_pixelSize = 2.0f * slope / height * cornerShare * sharpness;
    }

    void TextureViewer::updateLookahead(const math::Vec3& position)
    {
        constexpr float k_secondsAhead = 0.5f;
        constexpr float k_farthest = 20.0f;
        constexpr float k_jump = 5.0f;
        constexpr float k_longestFrame = 0.1f;

        const Clock::time_point now = Clock::now();
        const bool isFirst = m_lastUpdate == Clock::time_point{};
        const float seconds = std::clamp(std::chrono::duration<float>(now - m_lastUpdate).count(), 0.001f, k_longestFrame);
        const float distance = math::length(position - m_position);
        const float ahead = !isFirst && distance < k_jump ? distance / seconds * k_secondsAhead : 0.0f;
        const float fading = m_lookahead * std::exp2(-seconds / k_secondsAhead);

        m_lookahead = std::min(std::max(ahead, fading), k_farthest);
        m_lastUpdate = now;
    }

    float TextureViewer::getDistance(const math::AABB& bounds) const
    {
        const math::Vec3 gap = math::max(math::max(bounds.min - m_position, m_position - bounds.max), math::Vec3(0.0f));
        return std::max(math::length(gap) - m_lookahead, 0.0f);
    }

    float TextureViewer::getMetresPerPixel(float distance) const
    {
        return m_isOrthographic ? m_pixelSize : distance * m_pixelSize;
    }

    bool TextureViewer::sees(const math::AABB& bounds) const
    {
        return math::intersects(m_frustum, bounds);
    }
} //namespace vlx::engine
