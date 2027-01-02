#include "new_material_dialog.hpp"

#include "asset_folders.hpp"

#include "engine/assets/material_file.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <system_error>
#include <utility>

namespace vlx::editor
{
    NewMaterialDialog::NewMaterialDialog(engine::assets::AssetDatabase& database) : ui::Dialog("New Material"), m_database(database)
    {
        constexpr float k_contentHeight = 62.0f;
        constexpr float k_gap = 8.0f;

        setContentHeight(k_contentHeight);
        onCancelled = [this] { close(); };
        addButton("Cancel").onClicked = onCancelled;

        m_create = &addButton("Create");
        m_create->setStyle(ui::ButtonStyle::Accent);
        m_create->onClicked = [this] { create(); };

        ui::Widget& content = getContent();
        content.setLayout({ui::Direction::Column, k_gap});

        m_name = &content.add<ui::TextField>();
        m_name->setPlaceholder("Material name");
        m_name->onChanged = [this](const std::string&) { checkName(); };
        m_name->onSubmitted = [this](const std::string&) { create(); };

        m_note = &content.add<ui::Label>("");
        m_note->setElide(ui::Elide::End);
    }

    void NewMaterialDialog::show(const std::filesystem::path& folder)
    {
        m_folder = folder;
        m_parentMaterial.clear();
        setTitle("New Material");
        start(engine::assets::suggestMaterialName(folder));
    }

    void NewMaterialDialog::showForChild(const std::filesystem::path& parent)
    {
        m_folder = parent.parent_path();
        m_parentMaterial = parent;
        setTitle("Make Child Material");
        start(engine::assets::suggestMaterialName(m_folder, core::toUtf8(parent.stem()) + "_Child"));
    }

    void NewMaterialDialog::start(const std::string& name)
    {
        m_name->setText(name);
        checkName();

        open();
        m_name->requestFocus();
        m_name->selectAll();
    }

    void NewMaterialDialog::checkName()
    {
        std::error_code error;
        m_file = engine::assets::makeMaterialPath(m_folder, m_name->getText());

        if(m_file && std::filesystem::exists(*m_file, error))
        {
            m_file.reset();
            warn("A material with this name already exists.");
        }
        else if(!m_file && !core::trim(m_name->getText()).empty())
        {
            warn("This name can not be used for a file.");
        }
        else
        {
            m_note->setStyle(ui::TextStyle::Dim);
            m_note->setText("Saved in " + AssetFolders::getShownPath(m_folder, m_database.getRoot()));
        }

        m_create->setEnabled(m_file.has_value());
    }

    void NewMaterialDialog::create()
    {
        checkName();

        if(!m_file)
            return;

        const std::filesystem::path file = m_file->lexically_normal();
        engine::assets::MaterialFile material;

        if(!m_parentMaterial.empty())
            material.parent = engine::assets::MaterialParent{m_database.makeReference(m_parentMaterial)};

        if(!engine::assets::saveMaterial(file, material))
        {
            warn("The material could not be saved. The log says why.");
            return;
        }

        close();
        m_database.scan(m_database.getRoot());

        if(onCreated)
            onCreated(file);
    }

    void NewMaterialDialog::warn(std::string text)
    {
        m_note->setStyle(ui::TextStyle::Warning);
        m_note->setText(std::move(text));
    }
} //namespace vlx::editor
