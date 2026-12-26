#ifndef VLX_EDITOR_VIEWPORT_CAMERA_HPP
#define VLX_EDITOR_VIEWPORT_CAMERA_HPP

#include "editor_camera.hpp"

#include "engine/camera.hpp"
#include "engine/scene.hpp"

#include <optional>

namespace vlx::editor
{
    class ViewportCamera
    {
    public:
        explicit ViewportCamera(EditorCamera& editorCamera);

        void update(engine::Entity gameCamera, bool playing);

        const engine::Camera& getCamera() const;
        bool hasCut() const;

    private:
        static void copyView(const engine::Camera& from, engine::Camera& to);

        EditorCamera& m_editorCamera;
        engine::Camera m_camera;
        engine::Entity m_gameCamera;
        std::optional<engine::Camera> m_beforePlay;
        bool m_cut{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_VIEWPORT_CAMERA_HPP
