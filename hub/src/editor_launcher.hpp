#ifndef VLX_FOLIO_EDITOR_LAUNCHER_HPP
#define VLX_FOLIO_EDITOR_LAUNCHER_HPP

#include "vellumix/platform/child_process.hpp"
#include "vellumix/project/project.hpp"

#include <filesystem>
#include <memory>

namespace vlx::folio
{
    class EditorLauncher
    {
    public:
        enum class State
        {
            Idle,
            Running,
            NotStarted,
            Failed
        };

        EditorLauncher();

        void open(const project::Project& project);
        void update();
        void forgetFailure();

        State getState() const;
        const project::Project& getProject() const;
        const std::filesystem::path& getEditorFile() const;
        const std::filesystem::path& getLogFile() const;

    private:
        std::filesystem::path m_editorFile;
        std::filesystem::path m_logFile;
        std::unique_ptr<platform::ChildProcess> m_editor;
        project::Project m_project;
        State m_state{State::Idle};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_EDITOR_LAUNCHER_HPP
