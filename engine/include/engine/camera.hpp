#ifndef VLX_ENGINE_CAMERA_HPP
#define VLX_ENGINE_CAMERA_HPP

#include <cstdint>

#include "vellumix/math/math.hpp"

namespace vlx::engine
{
    class Entity;

    class Camera
    {
    public:
        enum class ProjectionMode : uint8_t
        {
            Perspective = 0,
            Orthographic = 1
        };

        Camera();

        [[nodiscard]] const vlx::math::Vec3& getPosition() const;
        [[nodiscard]] const vlx::math::Vec3& getForward() const;
        [[nodiscard]] const vlx::math::Vec3& getUp() const;
        [[nodiscard]] const vlx::math::Vec3& getRight() const;
        [[nodiscard]] vlx::math::Mat4 getViewMatrix() const;
        [[nodiscard]] float getPitch() const;
        [[nodiscard]] float getYaw() const;
        [[nodiscard]] vlx::math::Mat4 getProjectionMatrix() const;

        [[nodiscard]] float getFOV() const;
        [[nodiscard]] float getNear() const;
        [[nodiscard]] float getFar() const;
        [[nodiscard]] float getAspect() const;
        [[nodiscard]] ProjectionMode getProjectionMode() const;
        [[nodiscard]] float getOrthographicSize() const;
        [[nodiscard]] float getExposure() const;
        [[nodiscard]] float getExposureScale() const;

        void setYaw(float yaw);
        void setPitch(float pitch);
        void setRotation(const vlx::math::Quat& rotation);
        void setPosition(const vlx::math::Vec3 &position);
        void setFOV(float fov);
        void setAspect(float aspect);
        void setNear(float nearPlane);
        void setFar(float farPlane);
        void setProjectionMode(ProjectionMode mode);
        void setOrthographicSize(float size);
        void setExposure(float ev100);

        void lookThrough(Entity entity);

        ~Camera() = default;

    private:
        void updateCameraVectors();

        vlx::math::Vec3 m_position{0.0f, 0.0f, 3.0f};
        vlx::math::Vec3 m_up{0.0f, 1.0f, 0.0f};
        vlx::math::Vec3 m_right{1.0f, 0.0f, 0.0f};
        vlx::math::Vec3 m_forward{0.0f, 0.0f, -1.0f};

        float m_yaw{-90.0f};
        float m_pitch{0.0f};

        float m_fov{60.0f};
        float m_aspect{16.0f / 9.0f};
        float m_near{0.1f};
        float m_far{1000.0f};
        float m_orthographicSize{10.0f};
        float m_exposure{15.0f};
        ProjectionMode m_projectionMode{ProjectionMode::Perspective};
    };

} //namespace vlx::engine

#endif //VLX_ENGINE_CAMERA_HPP