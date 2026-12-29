#ifndef VLX_EDITOR_FILE_MENU_HPP
#define VLX_EDITOR_FILE_MENU_HPP

#include "scene_document.hpp"

#include "vellumix/ui/action.hpp"
#include "vellumix/ui/menu.hpp"
#include "vellumix/ui/root.hpp"

#include <functional>
#include <string>

namespace vlx::editor
{
    class FileMenu
    {
    public:
        FileMenu(ui::Root& root, ui::Menu& menu, SceneDocument& document);
        FileMenu(const FileMenu&) = delete;
        FileMenu& operator=(const FileMenu&) = delete;

        void setSaveShortcut(ui::Shortcut shortcut);

        std::function<void()> onStarting;

    private:
        ui::Action& addAction(ui::Root& root, std::string text, ui::Shortcut shortcut, void (SceneDocument::*command)());
        void updateActions();
        void listScenes(ui::Menu& menu);
        bool addLockedNote(ui::Menu& menu) const;
        void addNote(ui::Menu& menu, std::string text) const;

        SceneDocument& m_document;
        ui::Action* m_new{nullptr};
        ui::Action* m_save{nullptr};
        ui::Action* m_saveAs{nullptr};
        ui::Action* m_setDefault{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_FILE_MENU_HPP
