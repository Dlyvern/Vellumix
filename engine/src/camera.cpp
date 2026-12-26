#include "engine/camera.hpp"

#include "engine/components/camera.hpp"
#include "engine/scene.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::engine
{
    Camera::Camera()
    {
        updateCameraVectors();
    }

    const vlx::math::Vec3& Camera::getPosition() const
    {
        return m_position;
    }

    const vlx::math::Vec3& Camera::getForward() const
    {
        return m_forward;
    }

    const vlx::math::Vec3& Camera::getUp() const
    {
        return m_up;
    }

    const vlx::math::Vec3& Camera::getRight() const
    {
        return m_right;
    }

    vlx::math::Mat4 Camera::getViewMatrix() const
    {
        return vlx::math::lookAt(m_position, m_position + m_forward, m_up);
    }

    float Camera::getPitch() const
    {
        return m_pitch;
    }

    float Camera::getYaw() const
    {
        return m_yaw;
    }

    float Camera::getFOV() const
    {
        return m_fov;
    }

    float Camera::getNear() const
    {
        return m_near;
    };

    float Camera::getFar() const
    {
        return m_far;
    };

    float Camera::getAspect() const
    {
        return m_aspect;
    }

    Camera::ProjectionMode Camera::getProjectionMode() const
    {
        return m_projectionMode;
    }

    float Camera::getOrthographicSize() const
    {
        return m_orthographicSize;
    }

    vlx::math::Mat4 Camera::getProjectionMatrix() const
    {
        vlx::math::Mat4 proj{1.0f};

        if (m_projectionMode == ProjectionMode::Orthographic)
        {
            const float halfHeight = std::max(m_orthographicSize * 0.5f, 0.001f);
            const float halfWidth = std::max(halfHeight * m_aspect, 0.001f);
            proj = vlx::math::ortho(-halfWidth, halfWidth, -halfHeight, halfHeight, m_near, m_far);
        }
        else
            proj = vlx::math::perspective(vlx::math::radians(m_fov), m_aspect, m_near, m_far);

        return proj;
    }

    void Camera::setYaw(float yaw)
    {
        m_yaw = yaw;
        updateCameraVectors();
    }

    void Camera::setFOV(float fov)
    {
        m_fov = vlx::math::clamp(fov, 1.0f, 179.0f);
    }

    void Camera::setAspect(float aspect)
    {
        m_aspect = std::max(aspect, 0.001f);
    }

    void Camera::setNear(float nearPlane)
    {
        m_near = std::max(nearPlane, 0.001f);
        if (m_far <= m_near)
            m_far = m_near + 0.001f;
    }

    void Camera::setFar(float farPlane)
    {
        m_far = std::max(farPlane, m_near + 0.001f);
    }

    void Camera::setProjectionMode(ProjectionMode mode)
    {
        m_projectionMode = mode;
    }

    void Camera::setOrthographicSize(float size)
    {
        m_orthographicSize = std::max(size, 0.001f);
    }

    float Camera::getExposure() const
    {
        return m_exposure;
    }

    float Camera::getExposureScale() const
    {
        return 1.0f / (1.2f * std::exp2(m_exposure));
    }

    void Camera::setExposure(float ev100)
    {
        m_exposure = ev100;
    }

    void Camera::setPosition(const vlx::math::Vec3 &position)
    {
        m_position = position;
    }

    void Camera::setPitch(float pitch)
    {
        m_pitch = vlx::math::clamp(pitch, -89.0f, 89.0f);
        updateCameraVectors();
    }

    void Camera::setRotation(const vlx::math::Quat& rotation)
    {
        const vlx::math::Quat unit = vlx::math::normalize(rotation);

        m_forward = unit * vlx::math::Vec3(0.0f, 0.0f, -1.0f);
        m_right = unit * vlx::math::Vec3(1.0f, 0.0f, 0.0f);
        m_up = unit * vlx::math::Vec3(0.0f, 1.0f, 0.0f);

        m_yaw = vlx::math::degrees(std::atan2(m_forward.z, m_forward.x));
        m_pitch = vlx::math::degrees(std::asin(vlx::math::clamp(m_forward.y, -1.0f, 1.0f)));
    }

    void Camera::lookThrough(Entity entity)
    {
        const components::Camera* camera = entity.get<components::Camera>();

        if(!camera)
            return;

        setPosition(entity.getWorldPosition());
        setRotation(entity.getWorldRotation());
        setProjectionMode(ProjectionMode::Perspective);
        setFOV(camera->fieldOfView);
        setNear(camera->nearPlane);
        setFar(camera->farPlane);
    }

    void Camera::updateCameraVectors()
    {
        vlx::math::Vec3 forward;
        forward.x = std::cos(vlx::math::radians(m_yaw)) * std::cos(vlx::math::radians(m_pitch));
        forward.y = std::sin(vlx::math::radians(m_pitch));
        forward.z = std::sin(vlx::math::radians(m_yaw)) * std::cos(vlx::math::radians(m_pitch));
        
        m_forward = vlx::math::normalize(forward);
        m_right = vlx::math::normalize(vlx::math::cross(m_forward, vlx::math::Vec3(0.0f, 1.0f, 0.0f)));
        m_up = vlx::math::normalize(vlx::math::cross(m_right, m_forward));
    }
} //namespace vlx::engine