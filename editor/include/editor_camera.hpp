#ifndef VLX_EDITOR_EDITOR_CAMERA_HPP
#define VLX_EDITOR_EDITOR_CAMERA_HPP

#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/scene.hpp"
#include "vellumix/platform/window.hpp"

namespace vlx::editor
{
    class EditorCamera
    {
    public:
        EditorCamera();

        void update(const platform::Input& input, platform::Window& window, float dt);
        void animate(float dt);

        void focus(const math::Vec3& center, float radius);
        void frame(engine::Entity entity, const engine::AssetStore& assets);
        void visit(const math::Vec3& center, float radius);
        void cancelFocus();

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

        bool m_focusing{false};
        float m_focusTime{0.0f};
        math::Vec3 m_focusFrom{0.0f};
        math::Vec3 m_focusTo{0.0f};
    };

} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_CAMERA_HPP
