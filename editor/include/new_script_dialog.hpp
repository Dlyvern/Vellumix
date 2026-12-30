#ifndef VLX_EDITOR_NEW_SCRIPT_DIALOG_HPP
#define VLX_EDITOR_NEW_SCRIPT_DIALOG_HPP

#include "new_script.hpp"

#include "vellumix/project/project.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/text_field.hpp"

#include <functional>
#include <string>

namespace vlx::editor
{
    class NewScriptDialog : public ui::Dialog
    {
    public:
        NewScriptDialog();

        void show(project::Project& project);

        std::function<void(const NewScript::Created&)> onCreated;

    private:
        void checkName();
        void create();
        void setNote(std::string text, ui::TextStyle style);

        project::Project* m_project{nullptr};
        ui::TextField* m_name{nullptr};
        ui::Label* m_note{nullptr};
        ui::Button* m_create{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_NEW_SCRIPT_DIALOG_HPP
