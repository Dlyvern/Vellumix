#ifndef VLX_EDITOR_EDITOR_CAMERA_HPP
#define VLX_EDITOR_EDITOR_CAMERA_HPP

#include "engine/camera.hpp"
#include "vellumix/platform/window.hpp"

namespace vlx::editor
{
    class EditorCamera
    {
    public:
        void update(const platform::Input& input, platform::Window& window, float dt);

        engine::Camera& getCamera();
        const engine::Camera& getCamera() const;

        float getSpeed() const;
        void setSpeed(float speed);

        float getSensitivity() const;
        void setSensitivity(float degreesPerPixel);

    private:
        engine::Camera m_camera;
        float m_speed{3.0f};
        float m_sensitivity{0.1f};
        float m_boost{4.0f};
    };

} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_CAMERA_HPP
