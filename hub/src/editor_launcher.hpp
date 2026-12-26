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
            Failed
        };

        void open(const project::Project& project);
        void update();

        State getState() const;

    private:
        std::unique_ptr<platform::ChildProcess> m_editor;
        State m_state{State::Idle};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_EDITOR_LAUNCHER_HPP
