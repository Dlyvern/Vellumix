#include "tools/test_mode.hpp"

#include "editor.hpp"
#include "editor_camera.hpp"

#include <stdexcept>

namespace vlx::editor::tools
{
    TestMode::Session::Session(TestMode& mode) : m_mode(mode)
    {

    }

    TestMode::Session::~Session()
    {
        m_mode.end();
    }

    TestMode::TestMode(Editor& editor, EditorCamera& camera) : m_editor(editor), m_editorCamera(camera)
    {

    }

    std::unique_ptr<TestMode::Session> TestMode::start(const Options& options)
    {
        if(m_active)
            throw std::runtime_error("Another capture or measurement is still running");

        EditorSettings settings = m_editor.getSettings();

        m_active = true;
        m_options = options;
        m_camera = m_editorCamera.getCamera();
        m_vsync = settings.vsync;
        m_maxFps = settings.maxFps;
        m_autoExposure = settings.autoExposure.enabled;
        m_exposure = settings.exposure;

        settings.vsync = false;
        settings.maxFps = 0;

        if(options.exposure)
        {
            settings.autoExposure.enabled = false;
            settings.exposure = *options.exposure;
        }

        m_editorCamera.cancelFocus();
        m_editor.setSettings(settings);

        return std::unique_ptr<Session>(new Session(*this));
    }

    bool TestMode::isActive() const
    {
        return m_active;
    }

    bool TestMode::isTimeFrozen() const
    {
        return m_active && m_options.freezeTime;
    }

    void TestMode::end()
    {
        EditorSettings settings = m_editor.getSettings();
        settings.vsync = m_vsync;
        settings.maxFps = m_maxFps;

        if(m_options.exposure)
        {
            settings.autoExposure.enabled = m_autoExposure;
            settings.exposure = m_exposure;
        }

        m_editor.setSettings(settings);
        m_editorCamera.cancelFocus();
        m_editorCamera.getCamera() = m_camera;
        m_active = false;
    }
} //namespace vlx::editor::tools
