#ifndef VLX_EDITOR_TOOLS_TEST_MODE_HPP
#define VLX_EDITOR_TOOLS_TEST_MODE_HPP

#include "engine/camera.hpp"

#include <memory>
#include <optional>

namespace vlx::editor
{
    class Editor;
    class EditorCamera;
}

namespace vlx::editor::tools
{
    class TestMode
    {
    public:
        struct Options
        {
            bool freezeTime{false};
            std::optional<float> exposure;
        };

        class Session
        {
        public:
            ~Session();
            Session(const Session&) = delete;
            Session& operator=(const Session&) = delete;

        private:
            friend class TestMode;
            explicit Session(TestMode& mode);

            TestMode& m_mode;
        };

        TestMode(Editor& editor, EditorCamera& camera);
        TestMode(const TestMode&) = delete;
        TestMode& operator=(const TestMode&) = delete;

        std::unique_ptr<Session> start(const Options& options);

        bool isActive() const;
        bool isTimeFrozen() const;

    private:
        void end();

        Editor& m_editor;
        EditorCamera& m_editorCamera;

        bool m_active{false};
        Options m_options;

        engine::Camera m_camera;
        bool m_vsync{false};
        int m_maxFps{0};
        bool m_autoExposure{false};
        float m_exposure{0.0f};
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_TEST_MODE_HPP
