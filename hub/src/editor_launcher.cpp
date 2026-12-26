#include "editor_launcher.hpp"

#include "vellumix/core/path.hpp"

namespace vlx::folio
{
    void EditorLauncher::open(const project::Project& project)
    {
        if(m_state == State::Running)
            return;

        platform::ChildProcessDesc desc;
        desc.executable = VLX_FOLIO_EDITOR;
        desc.arguments = {"--project", core::toUtf8(project.file)};
        desc.workingDirectory = VLX_FOLIO_WORKING_DIR;
        desc.logFile = VLX_FOLIO_EDITOR_LOG;

        m_project = project;
        m_editor = platform::ChildProcess::start(desc);
        m_state = m_editor ? State::Running : State::NotStarted;
    }

    void EditorLauncher::update()
    {
        if(m_state != State::Running || m_editor->isRunning())
            return;

        m_state = m_editor->getExitCode() == 0 ? State::Idle : State::Failed;
        m_editor.reset();
    }

    void EditorLauncher::forgetFailure()
    {
        if(m_state != State::Running)
            m_state = State::Idle;
    }

    EditorLauncher::State EditorLauncher::getState() const
    {
        return m_state;
    }

    const project::Project& EditorLauncher::getProject() const
    {
        return m_project;
    }
} //namespace vlx::folio
