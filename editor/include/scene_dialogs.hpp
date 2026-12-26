#ifndef VLX_EDITOR_SCENE_DIALOGS_HPP
#define VLX_EDITOR_SCENE_DIALOGS_HPP

#include "scene_document.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/root.hpp"
#include "vellumix/ui/text_field.hpp"

#include <string>

namespace vlx::editor
{
    class SceneDialogs
    {
    public:
        SceneDialogs(ui::Root& root, SceneDocument& document);
        SceneDialogs(const SceneDialogs&) = delete;
        SceneDialogs& operator=(const SceneDialogs&) = delete;

        void update();

    private:
        ui::Dialog& addDialog(ui::Root& root, std::string title);
        void addSaveAs(ui::Root& root);
        void openSaveAs();
        void showName();

        SceneDocument& m_document;
        SceneDocument::Dialog m_shown{SceneDocument::Dialog::None};
        ui::Dialog* m_changes{nullptr};
        ui::Dialog* m_saveAs{nullptr};
        ui::Dialog* m_message{nullptr};
        ui::TextField* m_name{nullptr};
        ui::Label* m_nameNote{nullptr};
        ui::Button* m_save{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SCENE_DIALOGS_HPP
