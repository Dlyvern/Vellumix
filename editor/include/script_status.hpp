#ifndef VLX_EDITOR_SCRIPT_STATUS_HPP
#define VLX_EDITOR_SCRIPT_STATUS_HPP

#include "project_scripts.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/widget.hpp"

#include <functional>

namespace vlx::editor
{
    class ScriptStatus : public ui::Widget
    {
    public:
        ScriptStatus();

        void show(const ProjectScripts& scripts);

        std::function<void()> onErrorsClicked;

    private:
        ui::Label* m_progress{nullptr};
        ui::Button* m_errors{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SCRIPT_STATUS_HPP
