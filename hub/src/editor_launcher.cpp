#include "editor_launcher.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/platform/process.hpp"
#include "vellumix/platform/user_directory.hpp"

#include <system_error>

namespace vlx::folio
{
    EditorLauncher::EditorLauncher() : m_editorFile(platform::getExecutableDirectory() / VLX_FOLIO_EDITOR_FILE), m_logFile(platform::getUserLogDirectory() / "Vellumix" / "Folio" / "Logs" / "editor.log")
    {

    }

    void EditorLauncher::open(const project::Project& project)
    {
        if(m_state == State::Running)
            return;

        std::error_code error;
        std::filesystem::create_directories(m_logFile.parent_path(), error);

        platform::ChildProcessDesc desc;
        desc.executable = m_editorFile;
        desc.arguments = {"--project", core::toUtf8(project.file)};
        desc.workingDirectory = m_editorFile.parent_path();
        desc.logFile = m_logFile;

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

    const std::filesystem::path& EditorLauncher::getEditorFile() const
    {
        return m_editorFile;
    }

    const std::filesystem::path& EditorLauncher::getLogFile() const
    {
        return m_logFile;
    }
} //namespace vlx::folio
