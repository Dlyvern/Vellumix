#include "file_menu.hpp"

#include "vellumix/platform/input.hpp"

#include <utility>
#include <vector>

namespace vlx::editor
{
    FileMenu::FileMenu(ui::Root& root, ui::Menu& menu, SceneDocument& document) : m_document(document)
    {
        using platform::Key;

        m_new = &addAction(root, "New Scene", {}, &SceneDocument::requestNew);
        m_save = &addAction(root, "Save Scene", {Key::S, {.control = true}}, &SceneDocument::requestSave);
        m_saveAs = &addAction(root, "Save Scene As...", {Key::S, {.control = true, .shift = true}}, &SceneDocument::requestSaveAs);
        m_setDefault = &addAction(root, "Set as Default Scene", {}, &SceneDocument::setDefaultScene);

        menu.onOpening = [this] { updateActions(); };
        menu.addItem(*m_new);

        ui::Menu& scenes = menu.addMenu("Open Scene");
        scenes.onOpening = [this, &scenes] { listScenes(scenes); };

        menu.addSeparator();
        menu.addItem(*m_save);
        menu.addItem(*m_saveAs);
        menu.addItem(*m_setDefault);
    }

    void FileMenu::setSaveShortcut(ui::Shortcut shortcut)
    {
        m_save->setShortcut(shortcut);
    }

    ui::Action& FileMenu::addAction(ui::Root& root, std::string text, ui::Shortcut shortcut, void (SceneDocument::*command)())
    {
        ui::Action& action = root.addAction(std::move(text), shortcut);
        action.onTriggered = [this, command]
        {
            if(onStarting)
                onStarting();

            (m_document.*command)();
        };

        return action;
    }

    void FileMenu::updateActions()
    {
        const bool isDefault = m_document.isDefaultScene();

        m_new->setEnabled(!m_document.isLocked());
        m_save->setEnabled(m_document.canSave());
        m_saveAs->setEnabled(m_document.canSave());
        m_setDefault->setEnabled(m_document.canSave() && !m_document.getPath().empty() && !isDefault);
        m_setDefault->setChecked(isDefault);
    }

    void FileMenu::listScenes(ui::Menu& menu)
    {
        menu.clear();

        if(addLockedNote(menu))
            return;

        const std::vector<SceneDocument::File> scenes = m_document.findScenes();

        if(scenes.empty())
            addNote(menu, "No scenes in the assets folder");

        for(const SceneDocument::File& scene : scenes)
        {
            ui::MenuItem& item = menu.addItem(scene.label, m_document.isDefaultScene(scene.id) ? "Default" : "");
            item.setChecked(scene.path == m_document.getPath());
            item.onClicked = [this, path = scene.path] { m_document.requestOpen(path); };
        }
    }

    bool FileMenu::addLockedNote(ui::Menu& menu) const
    {
        if(m_document.isLocked())
            addNote(menu, "Stop playing first");

        return m_document.isLocked();
    }

    void FileMenu::addNote(ui::Menu& menu, std::string text) const
    {
        menu.addItem(m_document.canSave() ? std::move(text) : "No project is open").setEnabled(false);
    }
} //namespace vlx::editor
