#ifndef VLX_FOLIO_EDITOR_LAUNCHER_HPP
#define VLX_FOLIO_EDITOR_LAUNCHER_HPP

#include "vellumix/platform/child_process.hpp"
#include "vellumix/project/project.hpp"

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

        void open(const project::Project& project);
        void update();
        void forgetFailure();

        State getState() const;
        const project::Project& getProject() const;

    private:
        std::unique_ptr<platform::ChildProcess> m_editor;
        project::Project m_project;
        State m_state{State::Idle};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_EDITOR_LAUNCHER_HPP
