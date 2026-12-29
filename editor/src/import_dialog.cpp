#include "import_dialog.hpp"

#include "asset_folders.hpp"

#include "engine/assets/material_file.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <utility>

namespace vlx::editor
{
    using engine::DetailLevel;
    using engine::assets::MeshSettings;
    using engine::assets::SpecularPacking;

    namespace
    {
        constexpr std::array<std::string_view, 4> k_detailNames{"Full", "High", "Normal", "Low"};
        constexpr const char* k_loadFailedText = "This model could not be loaded. The log says why.";
    } //namespace

    ImportDialog::ImportDialog(engine::ModelLoader& models, engine::assets::AssetDatabase& database) : ui::Dialog("Import Settings"), m_models(models), m_database(database)
    {
        constexpr float k_width = 760.0f;
        constexpr float k_contentHeight = 460.0f;
        constexpr float k_columnGap = 20.0f;

        setWidth(k_width);
        setContentHeight(k_contentHeight);

        ui::Widget& content = getContent();
        content.setLayout({ui::Direction::Row, k_columnGap});
        addSummary(content);
        addLists(content);
        addProgress(content);

        addButton("Cancel").onClicked = [this]
        {
            close();
            stopImport();
        };

        onCancelled = [this] { stopImport(); };

        m_apply = &addButton("Apply");
        m_apply->setStyle(ui::ButtonStyle::Accent);
        m_apply->onClicked = [this] { apply(); };
    }

    void ImportDialog::show(const std::filesystem::path& model)
    {
        if(needsImport(model))
        {
            importModel(model, {}, {});
            return;
        }

        std::optional<engine::ModelImport> import = m_models.readImport(model);
        const bool loaded = import.has_value();

        m_path = model;
        m_import = std::move(import).value_or(engine::ModelImport{});

        setTitle("Import Settings: " + core::toUtf8(model.filename()));
        setText(loaded ? "" : k_loadFailedText);
        m_apply->setText("Apply");
        m_apply->setEnabled(loaded);

        open();
        showProgress(false);
        showImport();
    }

    void ImportDialog::importModel(const std::filesystem::path& model, const std::filesystem::path& folder, ImportedCallback onImported)
    {
        m_path = model;
        m_folder = folder;
        m_onImported = std::move(onImported);
        m_importer = m_models.startImport(model);

        setTitle("Import " + core::toUtf8(model.filename()));
        m_apply->setText("Import");

        open();
        showImporter();
    }

    void ImportDialog::update()
    {
        std::erase_if(m_cancelledImporters, [](const std::unique_ptr<engine::ModelImporter>& importer) { return !importer->isBusy(); });

        if(!m_importer)
            return;

        const engine::ModelImporter::State before = m_importer->getState();
        m_importer->update();

        if(m_importer->getState() != before)
        {
            showImporter();
            return;
        }

        m_step->setText(m_importer->getStep());
        m_progress->setValue(m_importer->getFraction());
    }

    bool ImportDialog::needsImport(const std::filesystem::path& model)
    {
        engine::assets::AssetMeta meta;
        return engine::assets::loadAssetMeta(engine::assets::getMetaPath(model), meta) && meta.needsImport;
    }

    void ImportDialog::showImporter()
    {
        using State = engine::ModelImporter::State;

        const State state = m_importer->getState();

        if(state == State::Finished)
        {
            finishImport();
            return;
        }

        setText(getImporterText());
        m_apply->setEnabled(state == State::Ready || state == State::CopyFailed);
        showProgress(state == State::Reading || state == State::Copying);

        if(state == State::Ready || state == State::ReadFailed)
        {
            m_import = m_importer->getImport();
            showImport();
        }
    }

    void ImportDialog::showProgress(bool visible)
    {
        m_summary->setVisible(!visible);
        m_lists->setVisible(!visible);
        m_progressArea->setVisible(visible);

        if(!visible)
            return;

        m_step->setText(m_importer->getStep());
        m_progress->setValue(m_importer->getFraction());
        requestFocus();
    }

    std::string ImportDialog::getImporterText() const
    {
        using State = engine::ModelImporter::State;

        if(m_importer->getState() == State::ReadFailed)
            return k_loadFailedText;

        if(m_importer->getState() == State::CopyFailed)
            return "The files could not be copied. The log says why.";

        if(m_importer->isInProject())
            return "This model is new in the project. You can change these settings later too.";

        return std::format("The model and its textures are copied into a new folder in {}.", AssetFolders::getShownPath(m_folder, m_database.getRoot()));
    }

    void ImportDialog::finishImport()
    {
        const std::unique_ptr<engine::ModelImporter> importer = std::move(m_importer);
        const std::filesystem::path& model = importer->getModelPath();

        if(!importer->isInProject() || m_importsMaterials->isChecked())
            m_database.scan(m_database.getRoot());

        m_models.changeSettings(model, importer->getImport().settings);
        close();

        if(const ImportedCallback onImported = std::exchange(m_onImported, {}))
            onImported(model);
    }

    void ImportDialog::stopImport()
    {
        if(!m_importer)
            return;

        m_importer->cancel();
        m_cancelledImporters.push_back(std::move(m_importer));
        m_onImported = {};
    }

    void ImportDialog::addSummary(ui::Widget& parent)
    {
        constexpr float k_width = 240.0f;
        constexpr float k_boxHeight = 200.0f;
        constexpr float k_gap = 8.0f;

        m_summary = &parent.add<ui::Widget>();
        ui::Widget& column = *m_summary;
        column.setLayout({ui::Direction::Column, k_gap});
        column.setSize({k_width, 0.0f});

        m_box = &column.add<ModelBox>();
        m_box->setSize({k_width, k_boxHeight});

        m_size = &column.add<ui::Label>("");
        m_counts = &column.add<ui::Label>("");
        m_counts->setStyle(ui::TextStyle::Dim);
        m_counts->setElide(ui::Elide::End);

        m_packingArea = &column.add<ui::Widget>();
        m_packingArea->setLayout({ui::Direction::Column, k_gap, {0.0f, k_gap}});
        m_packingArea->setTooltip("Many games keep occlusion, roughness and metal in the specular texture. Choose Ordinary if surfaces look wrong, for example too shiny.");
        m_packingArea->add<ui::Label>("Specular textures contain").setStyle(ui::TextStyle::Dim);

        m_packing = &m_packingArea->add<ui::ComboBox>();
        m_packing->setItems({"Occlusion, roughness, metal", "Ordinary specular"});
        m_packing->onSelected = [this](size_t choice) { m_import.settings.specularPacking = static_cast<SpecularPacking>(choice); };

        addMissingTextures(column);
    }

    void ImportDialog::addMissingTextures(ui::Widget& parent)
    {
        constexpr float k_gap = 4.0f;

        m_missingArea = &parent.add<ui::Widget>();
        m_missingArea->setLayout({ui::Direction::Column, k_gap, {0.0f, k_gap}});
        m_missingArea->setStretch(1.0f);
        m_missingArea->setTooltip("The model uses these files, but they are not where it expects them.\nPut them beside the model or into a folder named \"textures\" beside it, then import it again.");

        m_missingCount = &m_missingArea->add<ui::Label>("");
        m_missingCount->setStyle(ui::TextStyle::Warning);

        m_missingList = &m_missingArea->add<ui::TreeView>();
        m_missingList->setStretch(1.0f);
    }

    void ImportDialog::addProgress(ui::Widget& parent)
    {
        constexpr float k_gap = 12.0f;

        m_progressArea = &parent.add<ui::Widget>();
        m_progressArea->setLayout({ui::Direction::Column, k_gap});
        m_progressArea->setStretch(1.0f);
        m_progressArea->setVisible(false);

        m_progressArea->add<ui::Widget>().setStretch(1.0f);
        m_step = &m_progressArea->add<ui::Label>("");
        m_progress = &m_progressArea->add<ui::ProgressBar>();
        m_progressArea->add<ui::Widget>().setStretch(1.0f);
    }

    void ImportDialog::addLists(ui::Widget& parent)
    {
        constexpr float k_gap = 8.0f;

        m_lists = &parent.add<ui::Widget>();
        ui::Widget& column = *m_lists;
        column.setLayout({ui::Direction::Column, k_gap});
        column.setStretch(1.0f);

        m_tabs = &column.add<ui::TabBar>();
        m_tabs->addTab("Materials");
        m_tabs->addTab("Meshes");
        m_tabs->onSelected = [this](size_t) { showList(); };

        addMaterialImport(column);

        m_search = &column.add<ui::TextField>();
        m_search->onChanged = [this](const std::string& text)
        {
            m_list->setFilter([text](const ui::TreeItem& item) { return core::containsIgnoreCase(item.getText(), text); });
            m_list->setSelected(nullptr);
            showMeshOptions();
        };

        m_list = &column.add<ui::TreeView>();
        m_list->setStretch(1.0f);
        m_list->setMultiSelect(true);
        m_list->onSelected = [this](ui::TreeItem*) { showMeshOptions(); };

        m_materialNote = &column.add<ui::Label>("To change a material, double click its file in the Content Browser.");
        m_materialNote->setStyle(ui::TextStyle::Dim);

        addMeshOptions(column);
    }

    void ImportDialog::addMaterialImport(ui::Widget& parent)
    {
        constexpr float k_gap = 12.0f;

        m_materialImport = &parent.add<ui::Widget>();
        m_materialImport->setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

        m_importsMaterials = &m_materialImport->add<ui::Checkbox>("Import materials");
        m_importsMaterials->setTooltip("Makes a file in the project for every material that has none yet. Only a material with a file can be changed in the editor.\nA file that is already there is used and never overwritten.");
        m_importsMaterials->onChanged = [this](bool imports) { m_materialFolder->setEnabled(imports); };

        m_materialFolder = &m_materialImport->add<ui::TextField>();
        m_materialFolder->setStretch(1.0f);
        m_materialFolder->setPlaceholder("The folder of the model");
        m_materialFolder->setTooltip("The folder for the material files, inside the folder of the model. Start with / to begin at Content, for example /Materials.");
    }

    void ImportDialog::addMeshOptions(ui::Widget& parent)
    {
        constexpr float k_gap = 8.0f;
        constexpr float k_swayStep = 0.01f;
        constexpr float k_swayValueWidth = 44.0f;

        m_meshOptions = &parent.add<ui::Widget>();
        m_meshOptions->setLayout({ui::Direction::Column, k_gap});

        m_detail = &addRow(*m_meshOptions, "Detail").add<ui::ComboBox>();
        m_detail->setStretch(1.0f);
        m_detail->setTooltip("Full always draws every triangle. Normal follows the Model detail of the settings, High keeps the mesh finer for longer, Low makes it simpler sooner.");
        m_detail->onSelected = [this](size_t choice) { changeDetail(choice); };

        ui::Widget& sway = addRow(*m_meshOptions, "Sway");

        m_sway = &sway.add<ui::Slider>();
        m_sway->setStretch(1.0f);
        m_sway->setStep(k_swayStep);
        m_sway->setTooltip("How far the mesh bends in the wind, for trees, grass and bushes. The bottom stays where it is, the top moves the most. 0 is off, a tree is about 0.5, grass 1.\nTrembling leaves are \"Flutter\" in the material editor. The scene needs a Wind component.");
        m_sway->onChanged = [this](float value) { changeSway(value); };

        m_swayValue = &sway.add<ui::Label>("");
        m_swayValue->setSize({k_swayValueWidth, 0.0f});
    }

    ui::Widget& ImportDialog::addRow(ui::Widget& parent, std::string_view name)
    {
        constexpr float k_gap = 12.0f;

        auto& row = parent.add<ui::Widget>();
        row.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});
        row.add<ui::Label>(std::string(name)).setStyle(ui::TextStyle::Dim);
        return row;
    }

    void ImportDialog::showImport()
    {
        m_tabs->setSelected(0);
        showSummary();
        showMissingTextures();
        showMaterialImport();
        showList();
        m_list->requestFocus();
    }

    void ImportDialog::showMaterialImport()
    {
        const bool isCopied = m_importer && !m_importer->isInProject();
        const bool canImport = canImportMaterials();

        m_importsMaterials->setChecked(canImport);
        m_materialFolder->setText(isCopied ? std::string(engine::assets::k_materialFolder) : engine::assets::suggestMaterialFolder(m_path, m_import.settings));
        m_materialFolder->setEnabled(canImport);
    }

    void ImportDialog::showMissingTextures()
    {
        const std::vector<std::string>& textures = m_import.missingTextures;

        m_missingArea->setVisible(!textures.empty());
        m_missingCount->setText(std::format("{} {} not found", textures.size(), textures.size() == 1 ? "texture" : "textures"));
        m_missingList->clear();

        for(const std::string& texture : textures)
            m_missingList->addItem(texture.substr(texture.find_last_of("/\\") + 1));
    }

    void ImportDialog::showSummary()
    {
        const math::Vec3 size = m_import.bounds.max - m_import.bounds.min;

        m_box->setModelSize(size);
        m_size->setText(std::format("{:.2f} x {:.2f} x {:.2f} m", size.x, size.y, size.z));
        m_counts->setText(std::format("{} {}, {} triangles", m_import.meshes.size(), m_import.meshes.size() == 1 ? "mesh" : "meshes", m_import.triangleCount));

        m_packingArea->setVisible(m_import.hasPackedSpecular);
        m_packing->setSelected(static_cast<size_t>(m_import.settings.specularPacking));
    }

    void ImportDialog::showList()
    {
        m_search->setText("");
        m_search->setPlaceholder(showsMaterials() ? "Search materials..." : "Search meshes...");
        m_list->setFilter(nullptr);
        m_list->clear();

        const size_t count = showsMaterials() ? m_import.materials.size() : m_import.meshes.size();

        for(size_t i = 0; i < count; ++i)
            m_list->addItem("").setId(i);

        showNames();

        if(!showsMaterials() && count > 0)
            m_list->setSelected(&m_list->getItem(0));

        m_materialImport->setVisible(showsMaterials() && canImportMaterials());
        m_materialNote->setVisible(showsMaterials());
        m_meshOptions->setVisible(!showsMaterials());
        showMeshOptions();
    }

    void ImportDialog::showNames()
    {
        for(size_t i = 0; i < m_list->getItemCount(); ++i)
        {
            ui::TreeItem& item = m_list->getItem(i);
            const size_t index = item.getId();
            item.setText(showsMaterials() ? getMaterialText(m_import.materials[index]) : getMeshText(m_import.meshes[index]));
        }
    }

    void ImportDialog::showMeshOptions()
    {
        if(showsMaterials())
            return;

        const std::vector<MeshSettings> selected = getSelectedMeshes();
        const MeshSettings shown = selected.empty() ? MeshSettings{} : selected.front();

        const bool sameDetail = std::ranges::all_of(selected, [&shown](const MeshSettings& mesh) { return mesh.detail == shown.detail; });
        const bool sameSway = std::ranges::all_of(selected, [&shown](const MeshSettings& mesh) { return mesh.sway == shown.sway; });

        std::vector<std::string> details(k_detailNames.begin(), k_detailNames.end());

        if(!sameDetail)
            details.push_back("Mixed");

        m_detail->setItems(std::move(details));
        m_detail->setSelected(sameDetail ? static_cast<size_t>(shown.detail) : k_detailNames.size());
        m_detail->setEnabled(!selected.empty());

        m_sway->setValue(shown.sway);
        m_sway->setEnabled(!selected.empty());
        m_swayValue->setText(sameSway ? std::format("{:.2f}", shown.sway) : "Mixed");
    }

    bool ImportDialog::showsMaterials() const
    {
        return m_tabs->getSelected() == 0;
    }

    bool ImportDialog::canImportMaterials() const
    {
        return std::ranges::any_of(m_import.materials, [](const engine::ModelImport::MaterialGuess& material) { return !material.hasFile; });
    }

    std::vector<MeshSettings> ImportDialog::getSelectedMeshes() const
    {
        std::vector<MeshSettings> meshes;

        for(const ui::TreeItem* item : m_list->getSelection())
            meshes.push_back(m_import.settings.getMesh(m_import.meshes[item->getId()]));

        return meshes;
    }

    std::string ImportDialog::getMaterialText(const engine::ModelImport::MaterialGuess& material)
    {
        const std::string name = material.name.empty() ? "(unnamed)" : material.name;
        return material.hasFile ? name + " \xC2\xB7 Material file" : name;
    }

    std::string ImportDialog::getMeshText(const std::string& mesh) const
    {
        std::string text = mesh.empty() ? "(unnamed)" : mesh;

        const MeshSettings settings = m_import.settings.getMesh(mesh);

        if(settings.detail != DetailLevel::Normal)
            text += std::format(" \xC2\xB7 {}", k_detailNames[static_cast<size_t>(settings.detail)]);

        if(settings.sway > 0.0f)
            text += std::format(" \xC2\xB7 Sway {:.2f}", settings.sway);

        return text;
    }

    void ImportDialog::changeDetail(size_t choice)
    {
        if(choice >= k_detailNames.size())
            return;

        for(const ui::TreeItem* item : m_list->getSelection())
            m_import.settings.meshes[m_import.meshes[item->getId()]].detail = static_cast<DetailLevel>(choice);

        showNames();
        showMeshOptions();
    }

    void ImportDialog::changeSway(float sway)
    {
        for(const ui::TreeItem* item : m_list->getSelection())
            m_import.settings.meshes[m_import.meshes[item->getId()]].sway = sway;

        showNames();
        showMeshOptions();
    }

    void ImportDialog::apply()
    {
        const std::optional<std::string> folderText = m_importsMaterials->isChecked() ? std::optional(m_materialFolder->getText()) : std::nullopt;
        const std::filesystem::path modelFolder = m_importer && !m_importer->isInProject() ? m_folder / m_path.stem() : m_path.parent_path();
        const std::optional<std::filesystem::path> materialFolder = engine::assets::findMaterialFolder(m_database.getRoot(), modelFolder, folderText.value_or(""));

        if(!materialFolder)
        {
            setText("This folder cannot be used for the materials. Write a name like Materials, or /Materials to start at Content.");
            return;
        }

        if(m_importer)
        {
            m_importer->copyInto(m_folder, m_import.settings, folderText);
            showImporter();
            return;
        }

        if(folderText)
        {
            if(!m_models.unpackMaterials(m_path, *materialFolder, m_import.settings))
            {
                setText("The materials could not be imported. The log says why.");
                return;
            }

            m_database.scan(m_database.getRoot());
        }

        if(m_models.changeSettings(m_path, m_import.settings))
            close();
        else
            setText("The import settings could not be saved. The log says why.");
    }
} //namespace vlx::editor
