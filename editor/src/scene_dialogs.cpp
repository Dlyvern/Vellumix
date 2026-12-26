#include "scene_dialogs.hpp"

#include <format>
#include <utility>

namespace vlx::editor
{
    SceneDialogs::SceneDialogs(ui::Root& root, SceneDocument& document) : m_document(document)
    {
        m_changes = &addDialog(root, "Save changes?");
        m_changes->addButton("Cancel").onClicked = m_changes->onCancelled;
        m_changes->addButton("Don't Save").onClicked = [this] { m_document.discardChanges(); };
        m_changes->addButton("Save").onClicked = [this] { m_document.saveChanges(); };

        addSaveAs(root);

        m_message = &addDialog(root, "Vellumix");
        m_message->addButton("OK").onClicked = m_message->onCancelled;
    }

    void SceneDialogs::update()
    {
        const SceneDocument::Dialog dialog = m_document.getDialog();

        if(dialog == m_shown)
            return;

        m_shown = dialog;
        m_changes->close();
        m_saveAs->close();
        m_message->close();

        switch(dialog)
        {
            case SceneDocument::Dialog::None:
                break;

            case SceneDocument::Dialog::SaveChanges:
                m_changes->setText(std::format("{} has changes that are not saved.", m_document.getSceneName()));
                m_changes->open();
                break;

            case SceneDocument::Dialog::SaveAs:
                openSaveAs();
                break;

            case SceneDocument::Dialog::Message:
                m_message->setText(m_document.getMessage());
                m_message->open();
                break;
        }
    }

    ui::Dialog& SceneDialogs::addDialog(ui::Root& root, std::string title)
    {
        auto& dialog = root.add<ui::Dialog>(std::move(title));
        dialog.onCancelled = [this] { m_document.closeDialog(); };
        return dialog;
    }

    void SceneDialogs::addSaveAs(ui::Root& root)
    {
        constexpr float k_contentHeight = 62.0f;
        constexpr float k_gap = 8.0f;

        m_saveAs = &addDialog(root, "Save Scene As");
        m_saveAs->setContentHeight(k_contentHeight);
        m_saveAs->addButton("Cancel").onClicked = m_saveAs->onCancelled;
        m_save = &m_saveAs->addButton("Save");
        m_save->onClicked = [this] { m_document.saveAs(m_name->getText()); };

        ui::Widget& content = m_saveAs->getContent();
        content.setLayout({ui::Direction::Column, k_gap});

        m_name = &content.add<ui::TextField>();
        m_name->setPlaceholder("Scene name");
        m_name->onChanged = [this](const std::string&) { showName(); };
        m_name->onSubmitted = [this](const std::string& name)
        {
            if(m_document.checkName(name) == SceneDocument::NameState::Free)
                m_document.saveAs(name);
        };

        m_nameNote = &content.add<ui::Label>("");
    }

    void SceneDialogs::openSaveAs()
    {
        m_name->setText(m_document.getPath().empty() ? std::string() : m_document.getSceneName());
        showName();
        m_saveAs->open();
        m_name->requestFocus();
        m_name->selectAll();
    }

    void SceneDialogs::showName()
    {
        using NameState = SceneDocument::NameState;

        const NameState state = m_document.checkName(m_name->getText());

        m_save->setText(state == NameState::Taken ? "Replace" : "Save");
        m_save->setEnabled(state == NameState::Free || state == NameState::Taken);
        m_nameNote->setStyle(state == NameState::Free || state == NameState::Empty ? ui::TextStyle::Dim : ui::TextStyle::Warning);

        if(state == NameState::Taken)
            m_nameNote->setText("A scene with this name already exists.");
        else if(state == NameState::Invalid)
            m_nameNote->setText("This name can not be used for a file.");
        else
            m_nameNote->setText("Saved in assets/scenes");
    }
} //namespace vlx::editor
