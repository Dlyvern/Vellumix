#ifndef VLX_FOLIO_NEW_PROJECT_DIALOG_HPP
#define VLX_FOLIO_NEW_PROJECT_DIALOG_HPP

#include "new_project.hpp"

#include "vellumix/project/project.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/text_field.hpp"

#include <filesystem>
#include <functional>
#include <string>

namespace vlx::folio
{
    class NewProjectDialog : public ui::Dialog
    {
    public:
        explicit NewProjectDialog(const ui::Font& titleFont);

        void ask(std::filesystem::path folder);

        std::function<void(const project::Project&)> onCreated;

    private:
        ui::TextField& addField(std::string label, std::string placeholder);
        NewProject getProject() const;
        void create();
        void showState();
        void showNote(std::string text, ui::TextStyle style, ui::Elide elide = ui::Elide::End);

        ui::TextField* m_name{nullptr};
        ui::TextField* m_folder{nullptr};
        ui::Label* m_note{nullptr};
        ui::Button* m_create{nullptr};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_NEW_PROJECT_DIALOG_HPP
