#include "import_dialog.hpp"

#include "linear_color.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <utility>

namespace vlx::editor
{
    using engine::DetailLevel;
    using engine::assets::AlphaMode;
    using engine::assets::MaterialSettings;
    using engine::assets::SpecularPacking;

    namespace
    {
        constexpr std::array<std::string_view, 4> k_detailNames{"Full", "High", "Normal", "Low"};
        constexpr float k_sliderStep = 0.01f;
        constexpr float k_sliderValueWidth = 44.0f;
        constexpr const char* k_loadFailedText = "This model could not be loaded. The log says why.";
    } //namespace

    ImportDialog::ImportDialog(engine::ModelLoader& models, engine::assets::AssetDatabase& database) : ui::Dialog("Import Settings"), m_models(models), m_database(database)
    {
        constexpr float k_width = 760.0f;
        constexpr float k_contentHeight = 420.0f;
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

        const std::filesystem::path folder = m_folder.lexically_relative(m_database.getRoot());
        const std::string shownFolder = folder == "." ? "Content" : "Content/" + core::toUtf8(folder.generic_u8string());
        return std::format("The model and its textures are copied into a new folder in {}.", shownFolder);
    }

    void ImportDialog::finishImport()
    {
        const std::unique_ptr<engine::ModelImporter> importer = std::move(m_importer);
        const std::filesystem::path& model = importer->getModelPath();

        if(!importer->isInProject())
            m_database.scan(m_database.getRoot());

        m_models.changeSettings(model, m_import.settings);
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

        m_search = &column.add<ui::TextField>();
        m_search->onChanged = [this](const std::string& text)
        {
            m_list->setFilter([text](const ui::TreeItem& item) { return core::containsIgnoreCase(item.getText(), text); });
            m_list->setSelected(nullptr);
            showOptions();
        };

        m_list = &column.add<ui::TreeView>();
        m_list->setStretch(1.0f);
        m_list->setMultiSelect(true);
        m_list->onSelected = [this](ui::TreeItem*) { showOptions(); };

        addMaterialOptions(column);
        addMeshOptions(column);
    }

    void ImportDialog::addMaterialOptions(ui::Widget& parent)
    {
        m_materialOptions = &addRow(parent, "Surface");

        m_surface = &m_materialOptions->add<ui::ComboBox>();
        m_surface->setStretch(1.0f);
        m_surface->setTooltip("Cut-out leaves holes where the colour texture is see-through, for example in leaves and fences");
        m_surface->onSelected = [this](size_t choice) { changeSurface(choice); };

        m_doubleSided = &m_materialOptions->add<ui::Checkbox>("Two-sided");
        m_doubleSided->setTooltip("Also draws the back of the surface");
        m_doubleSided->onChanged = [this](bool doubleSided) { changeSides(doubleSided); };

        m_textureOptions = &addRow(parent, "Textures");

        m_compression = &m_textureOptions->add<ui::ComboBox>();
        m_compression->setStretch(1.0f);
        m_compression->setTooltip("Compressed textures need a quarter of the video memory and lose a little colour. Uncompressed keeps every pixel as it is in the file.\nOnly for PNG, JPG, TGA, BMP and PSD files, a DDS file is used as it is. A texture stays uncompressed if any of its materials asks for it.");
        m_compression->onSelected = [this](size_t choice) { changeCompression(choice); };

        m_subsurface = addSliderRow(parent, "Subsurface", "Light from behind shines through, for example in leaves, curtains and paper. 0 is off, a leaf is about 0.5.");
        m_subsurface.slider->onChanged = [this](float subsurface) { changeMaterials(&MaterialSettings::subsurface, subsurface); };

        m_subsurfaceColorOptions = &addRow(parent, "Subsurface color");

        m_subsurfaceColor = &m_subsurfaceColorOptions->add<ui::ColorPicker>();
        m_subsurfaceColor->setStretch(1.0f);
        m_subsurfaceColor->setTooltip("Multiplied with the colour texture. White keeps the colour of the texture.");
        m_subsurfaceColor->onChanged = [this](ui::Color color) { changeSubsurfaceColor(color); };

        m_flutter = addSliderRow(parent, "Flutter", "How much the surface trembles in the wind, for leaves and grass. Not for bark and trunks. 0 is off, leaves are about 0.5.\nBending the whole plant is \"Sway\" in the Meshes tab. The scene needs a Wind component.");
        m_flutter.slider->onChanged = [this](float flutter) { changeMaterials(&MaterialSettings::flutter, flutter); };
    }

    void ImportDialog::addMeshOptions(ui::Widget& parent)
    {
        m_meshOptions = &addRow(parent, "Detail");

        m_detail = &m_meshOptions->add<ui::ComboBox>();
        m_detail->setStretch(1.0f);
        m_detail->setTooltip("Full always draws every triangle. Normal follows the Model detail of the settings, High keeps the mesh finer for longer, Low makes it simpler sooner.");
        m_detail->onSelected = [this](size_t choice) { changeDetail(choice); };

        m_sway = addSliderRow(parent, "Sway", "How far the mesh bends in the wind, for trees, grass and bushes. The bottom stays where it is, the top moves the most. 0 is off, a tree is about 0.5, grass 1.\nTrembling leaves are \"Flutter\" in the Materials tab. The scene needs a Wind component.");
        m_sway.slider->onChanged = [this](float sway) { changeSway(sway); };
    }

    ui::Widget& ImportDialog::addRow(ui::Widget& parent, std::string_view name)
    {
        constexpr float k_gap = 12.0f;

        auto& row = parent.add<ui::Widget>();
        row.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});
        row.add<ui::Label>(std::string(name)).setStyle(ui::TextStyle::Dim);
        return row;
    }

    ImportDialog::SliderRow ImportDialog::addSliderRow(ui::Widget& parent, std::string_view name, const std::string& tooltip)
    {
        SliderRow result;
        result.row = &addRow(parent, name);

        result.slider = &result.row->add<ui::Slider>();
        result.slider->setStretch(1.0f);
        result.slider->setStep(k_sliderStep);
        result.slider->setTooltip(tooltip);

        result.value = &result.row->add<ui::Label>("");
        result.value->setSize({k_sliderValueWidth, 0.0f});
        return result;
    }

    void ImportDialog::showImport()
    {
        m_tabs->setSelected(0);
        showSummary();
        showMissingTextures();
        showList();
        m_list->requestFocus();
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

        if(count > 0)
            m_list->setSelected(&m_list->getItem(0));

        m_materialOptions->setVisible(showsMaterials());
        m_textureOptions->setVisible(showsMaterials());
        m_subsurface.row->setVisible(showsMaterials());
        m_subsurfaceColorOptions->setVisible(showsMaterials());
        m_flutter.row->setVisible(showsMaterials());
        m_meshOptions->setVisible(!showsMaterials());
        m_sway.row->setVisible(!showsMaterials());
        showOptions();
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

    void ImportDialog::showOptions()
    {
        const std::vector<size_t> selection = getSelection();

        const auto findShared = [&selection](const auto& getValue) -> std::optional<size_t>
        {
            const size_t first = selection.empty() ? 0 : getValue(selection.front());
            const bool same = std::ranges::all_of(selection, [&](size_t index) { return getValue(index) == first; });
            return same ? std::optional(first) : std::nullopt;
        };

        if(showsMaterials())
        {
            const auto getMaterial = [this](size_t index) -> const MaterialGuess& { return m_import.materials[index]; };

            showChoice(*m_surface, {"Solid", "Cut-out"}, findShared([&](size_t index) { return static_cast<size_t>(getSurface(getMaterial(index))); }));
            m_surface->setEnabled(std::ranges::any_of(selection, [&](size_t index) { return getMaterial(index).hasTexture; }));

            m_doubleSided->setChecked(!selection.empty() && std::ranges::all_of(selection, [&](size_t index) { return isDoubleSided(getMaterial(index)); }));
            m_doubleSided->setEnabled(!selection.empty());

            showChoice(*m_compression, {"Compressed", "Uncompressed"}, findShared([&](size_t index) { return isCompressed(getMaterial(index)) ? size_t{0} : size_t{1}; }));
            m_compression->setEnabled(std::ranges::any_of(selection, [&](size_t index) { return getMaterial(index).canCompress; }));

            showMaterialSliders(selection);
        }
        else
        {
            showChoice(*m_detail, std::vector<std::string>(k_detailNames.begin(), k_detailNames.end()), findShared([&](size_t index) { return static_cast<size_t>(m_import.settings.getMesh(m_import.meshes[index]).detail); }));
            m_detail->setEnabled(!selection.empty());

            showSway(selection);
        }
    }

    template<typename GetValue>
    void ImportDialog::showSlider(const SliderRow& row, const std::vector<size_t>& selection, const GetValue& getValue)
    {
        const float shown = selection.empty() ? 0.0f : getValue(selection.front());
        const bool same = std::ranges::all_of(selection, [&](size_t index) { return getValue(index) == shown; });

        row.slider->setValue(shown);
        row.slider->setEnabled(!selection.empty());
        row.value->setText(same ? std::format("{:.2f}", shown) : "Mixed");
    }

    void ImportDialog::showSway(const std::vector<size_t>& selection)
    {
        showSlider(m_sway, selection, [this](size_t index) { return m_import.settings.getMesh(m_import.meshes[index]).sway; });
    }

    void ImportDialog::showMaterialSliders(const std::vector<size_t>& selection)
    {
        const auto getSettings = [this](size_t index) { return m_import.settings.getMaterial(m_import.materials[index].name); };
        const MaterialSettings shown = selection.empty() ? MaterialSettings{} : getSettings(selection.front());

        showSlider(m_subsurface, selection, [&](size_t index) { return getSettings(index).subsurface; });
        showSlider(m_flutter, selection, [&](size_t index) { return getSettings(index).flutter; });

        if(const ui::Color color = toSrgb(shown.subsurfaceColor); color != m_subsurfaceColor->getColor())
            m_subsurfaceColor->setColor(color);

        m_subsurfaceColor->setEnabled(std::ranges::any_of(selection, [&](size_t index) { return getSettings(index).subsurface > 0.0f; }));
    }

    void ImportDialog::showChoice(ui::ComboBox& box,std::vector<std::string> choices, std::optional<size_t> selected)
    {
        if(!selected)
            choices.push_back("Mixed");

        const size_t shown = selected.value_or(choices.size() - 1);
        box.setItems(std::move(choices));
        box.setSelected(shown);
    }

    bool ImportDialog::showsMaterials() const
    {
        return m_tabs->getSelected() == 0;
    }

    std::vector<size_t> ImportDialog::getSelection() const
    {
        std::vector<size_t> selection;

        for(const ui::TreeItem* item : m_list->getSelection())
            selection.push_back(item->getId());

        return selection;
    }

    std::string ImportDialog::getMaterialText(const MaterialGuess& material) const
    {
        const bool isCutOut = getSurface(material) == AlphaMode::Mask;
        const bool doubleSided = isDoubleSided(material);

        std::string text = material.name.empty() ? "(unnamed)" : material.name;

        if(isCutOut)
            text += " \xC2\xB7 Cut-out";

        if(doubleSided != isCutOut)
            text += doubleSided ? " \xC2\xB7 Two-sided" : " \xC2\xB7 One-sided";

        if(!isCompressed(material))
            text += " \xC2\xB7 Uncompressed";

        const MaterialSettings settings = m_import.settings.getMaterial(material.name);

        if(settings.subsurface > 0.0f)
            text += std::format(" \xC2\xB7 Subsurface {:.2f}", settings.subsurface);

        if(settings.flutter > 0.0f)
            text += std::format(" \xC2\xB7 Flutter {:.2f}", settings.flutter);

        return text;
    }

    std::string ImportDialog::getMeshText(const std::string& mesh) const
    {
        std::string text = mesh.empty() ? "(unnamed)" : mesh;

        const engine::assets::MeshSettings settings = m_import.settings.getMesh(mesh);

        if(settings.detail != DetailLevel::Normal)
            text += std::format(" \xC2\xB7 {}", k_detailNames[static_cast<size_t>(settings.detail)]);

        if(settings.sway > 0.0f)
            text += std::format(" \xC2\xB7 Sway {:.2f}", settings.sway);

        return text;
    }

    AlphaMode ImportDialog::getSurface(const MaterialGuess& material) const
    {
        return m_import.settings.getMaterial(material.name).alphaMode.value_or(material.alphaMode);
    }

    bool ImportDialog::isDoubleSided(const MaterialGuess& material) const
    {
        return m_import.settings.getMaterial(material.name).doubleSided.value_or(getSurface(material) == AlphaMode::Mask);
    }

    bool ImportDialog::isCompressed(const MaterialGuess& material) const
    {
        return m_import.settings.getMaterial(material.name).compressTextures;
    }

    void ImportDialog::setSurface(const MaterialGuess& material, AlphaMode surface)
    {
        m_import.settings.materials[material.name].alphaMode = surface == material.alphaMode ? std::nullopt : std::optional(surface);
    }

    void ImportDialog::setDoubleSided(const MaterialGuess& material, bool doubleSided)
    {
        const bool isUsual = doubleSided == (getSurface(material) == AlphaMode::Mask);
        m_import.settings.materials[material.name].doubleSided = isUsual ? std::nullopt : std::optional(doubleSided);
    }

    void ImportDialog::changeSurface(size_t choice)
    {
        if(choice > static_cast<size_t>(AlphaMode::Mask))
            return;

        for(const size_t index : getSelection())
        {
            const MaterialGuess& material = m_import.materials[index];

            if(material.hasTexture)
                setSurface(material, static_cast<AlphaMode>(choice));
        }

        showNames();
        showOptions();
    }

    void ImportDialog::changeSides(bool doubleSided)
    {
        for(const size_t index : getSelection())
            setDoubleSided(m_import.materials[index], doubleSided);

        showNames();
        showOptions();
    }

    void ImportDialog::changeCompression(size_t choice)
    {
        constexpr size_t k_uncompressed = 1;

        if(choice > k_uncompressed)
            return;

        for(const size_t index : getSelection())
        {
            const MaterialGuess& material = m_import.materials[index];

            if(material.canCompress)
                m_import.settings.materials[material.name].compressTextures = choice != k_uncompressed;
        }

        showNames();
        showOptions();
    }

    void ImportDialog::changeMaterials(float MaterialSettings::* setting, float value)
    {
        for(const size_t index : getSelection())
            m_import.settings.materials[m_import.materials[index].name].*setting = value;

        showNames();
        showOptions();
    }

    void ImportDialog::changeSubsurfaceColor(ui::Color color)
    {
        for(const size_t index : getSelection())
            m_import.settings.materials[m_import.materials[index].name].subsurfaceColor = toLinear(color);

        showOptions();
    }

    void ImportDialog::changeDetail(size_t choice)
    {
        if(choice >= k_detailNames.size())
            return;

        for(const size_t index : getSelection())
            m_import.settings.meshes[m_import.meshes[index]].detail = static_cast<DetailLevel>(choice);

        showNames();
        showOptions();
    }

    void ImportDialog::changeSway(float sway)
    {
        for(const size_t index : getSelection())
            m_import.settings.meshes[m_import.meshes[index]].sway = sway;

        showNames();
        showOptions();
    }

    void ImportDialog::apply()
    {
        if(m_importer)
        {
            m_importer->copyInto(m_folder);
            showImporter();
            return;
        }

        if(m_models.changeSettings(m_path, m_import.settings))
            close();
        else
            setText("The import settings could not be saved. The log says why.");
    }
} //namespace vlx::editor
