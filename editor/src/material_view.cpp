#include "material_view.hpp"

#include "shader/make_shader.hpp"

#include "engine/assets/shader_graph.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/action.hpp"
#include "vellumix/ui/canvas.hpp"

#include <format>
#include <utility>

namespace vlx::editor
{
    static constexpr math::Vec2 k_headerPadding(10.0f, 4.0f);

    MaterialView::MaterialView(const PreviewDesc& preview, AssetPictures& assetPictures, MaterialCompiler& compiler) : m_database(preview.database), m_pictures(preview.threadPool, preview.database, preview.scale), m_shader(compiler)
    {
        setLayout({ui::Direction::Column});

        addHeader();

        m_error = &add<ui::Widget>();
        m_error->setLayout({ui::Direction::Column, 0.0f, k_headerPadding});
        m_error->add<ui::Label>("This material file could not be read. The log says why.").setStyle(ui::TextStyle::Warning);

        m_dock = &add<ui::DockArea>();
        m_dock->setStretch(1.0f);
        addPanels(preview, assetPictures);
    }

    void MaterialView::open(const std::filesystem::path& path)
    {
        m_document.open(path);
        showDocument();
    }

    void MaterialView::refresh()
    {
        if(m_document.refresh())
            showDocument();
    }

    void MaterialView::compile()
    {
        const std::optional<engine::assets::ShaderGraph>& shader = m_document.getMaterial().shader;

        if(!shader)
            return;

        const MaterialShader::State state = m_shader.getState(*shader);

        if(state == MaterialShader::State::Changed || state == MaterialShader::State::Failed)
            m_shader.compile(*shader, m_database.getCacheDirectory());

        showCompiler();
    }

    void MaterialView::turnIntoShader()
    {
        engine::assets::MaterialFile material = m_document.getMaterial();
        material.shader = makeShader(material);
        m_document.change("Turn into Custom Shader", material);
        compile();
    }

    void MaterialView::turnIntoNormal()
    {
        engine::assets::MaterialFile material = m_document.getMaterial();
        material.shader.reset();
        m_document.change("Back to Normal Material", material);
    }

    bool MaterialView::isCustom() const
    {
        return m_document.getMaterial().shader.has_value();
    }

    void MaterialView::focusNodes()
    {
        if(isCustom())
            m_shaderNodes->focus();
        else
            m_nodes->focus();
    }

    void MaterialView::showAllNodes()
    {
        if(isCustom())
            m_shaderNodes->showAll();
        else
            m_nodes->showAll();
    }

    void MaterialView::finishEditing()
    {
        if(m_dock->containsFocus())
            focusNodes();
    }

    void MaterialView::reloadTextures()
    {
        m_preview->setMaterial(m_previewed, m_previewedProgram);
    }

    void MaterialView::update(bool interacting)
    {
        showChanges();
        m_nodes->updatePicker();
        m_values->updatePicker();
        m_shaderNodes->updatePicker();
        m_shaderValues->updatePicker();

        engine::assets::MaterialFile material = m_shown;

        if(interacting)
            material.alphaCutoff = m_previewed.alphaCutoff;

        if(material != m_previewed || m_shader.getProgram() != m_previewedProgram)
        {
            m_previewed = material;
            m_previewedProgram = m_shader.getProgram();
            m_preview->setMaterial(m_previewed, m_previewedProgram);
        }

        m_preview->setRunning(m_dock->isVisible() && m_previewPanel->isOpen());

        if(m_previewPanel->isVisible())
            m_preview->update();
    }

    bool MaterialView::isPreviewRunning() const
    {
        return m_preview->isRunning();
    }

    void MaterialView::renderPreview(gpu::CommandList& commands, engine::MaterialPreviewRenderer& renderer)
    {
        if(m_previewPanel->isVisible())
            m_preview->render(commands, renderer);
    }

    MaterialDocument& MaterialView::getDocument()
    {
        return m_document;
    }

    const MaterialDocument& MaterialView::getDocument() const
    {
        return m_document;
    }

    void MaterialView::onDraw(ui::Canvas& canvas)
    {
        if(m_dock->isVisible())
            canvas.drawRect(m_dock->getPosition(), m_dock->getSize(), getTheme().background, getTheme().radius);
    }

    void MaterialView::addHeader()
    {
        constexpr float k_gap = 16.0f;

        m_header = &add<ui::Widget>();
        m_header->setLayout({ui::Direction::Row, k_gap, k_headerPadding, ui::Align::Center});

        m_save = &m_header->add<ui::Button>("Save");
        m_save->setTooltip("Saves this material (Ctrl+S). Models in the scene that use it change at once.");
        m_save->onClicked = [this]
        {
            if(onSaveRequested)
                onSaveRequested();
        };

        m_compile = &m_header->add<ui::Button>("Compile");
        m_compile->onClicked = [this] { compile(); };

        m_path = &m_header->add<ui::Label>("");
        m_path->setStyle(ui::TextStyle::Dim);
        m_path->setElide(ui::Elide::Start);
        m_path->setStretch(1.0f);

        m_custom = &m_header->add<ui::Button>("");
        m_custom->onClicked = [this]
        {
            if(!isCustom())
                turnIntoShader();
            else if(onNormalRequested)
                onNormalRequested();
        };
    }

    void MaterialView::addPanels(const PreviewDesc& desc, AssetPictures& assetPictures)
    {
        constexpr float k_previewWidth = 300.0f;
        constexpr float k_valuesWidth = 300.0f;
        constexpr math::Vec2 k_padding(8.0f);

        ui::DockPanel& nodes = m_dock->addPanel("Nodes");
        nodes.setClosable(false);
        m_nodes = &nodes.getContent().add<MaterialNodes>(m_document, m_database, m_pictures, assetPictures);
        m_nodes->setStretch(1.0f);
        m_nodes->onSelected = [this] { showValues(); };

        m_shaderNodes = &nodes.getContent().add<ShaderNodes>(m_document, m_database, m_pictures, assetPictures);
        m_shaderNodes->setStretch(1.0f);
        m_shaderNodes->onSelected = [this] { showValues(); };

        m_previewPanel = &m_dock->addPanel("Preview", ui::DockSide::Left);
        m_previewPanel->setSize({k_previewWidth, 0.0f});
        m_previewPanel->getContent().setLayout({ui::Direction::Column, 0.0f, k_padding});
        m_preview = &m_previewPanel->getContent().add<PreviewView>(desc);
        m_preview->setStretch(1.0f);
        addPanelSwitch(*m_previewPanel, "Shows or hides the preview. While it is hidden it costs nothing.");

        ui::DockPanel& values = m_dock->addPanel("Values", ui::DockSide::Right);
        values.setSize({k_valuesWidth, 0.0f});
        values.getContent().setLayout({ui::Direction::Column, 0.0f, k_padding});
        m_values = &values.getContent().add<MaterialValues>(m_document, m_database, m_pictures, assetPictures);
        m_values->setStretch(1.0f);
        m_shaderValues = &values.getContent().add<ShaderValues>(m_document, m_database, m_pictures, assetPictures);
        m_shaderValues->setStretch(1.0f);
        addPanelSwitch(values, "Shows or hides the values of the selected box");

        m_dock->onChanged = [this] { showPanelSwitches(); };
        showPanelSwitches();
    }

    void MaterialView::addPanelSwitch(ui::DockPanel& panel, std::string tooltip)
    {
        auto& box = m_header->add<ui::Checkbox>(panel.getTitle());
        box.setTooltip(std::move(tooltip));
        box.onChanged = [&panel](bool) { panel.getToggleAction().trigger(); };
        m_switches.push_back({&panel, &box});
    }

    void MaterialView::showDocument()
    {
        const std::string path = core::toUtf8(m_document.getPath().lexically_relative(m_database.getRoot()).generic_u8string());
        m_path->setText(path);
        m_path->setTooltip(path);

        m_error->setVisible(!m_document.isOpen());
        m_dock->setVisible(m_document.isOpen());

        for(const PanelSwitch& panelSwitch : m_switches)
            panelSwitch.box->setEnabled(m_document.isOpen());

        m_custom->setEnabled(m_document.isOpen());

        m_shader.reset();
        m_shown = m_shader.makeShown(m_document.getMaterial());
        m_previewed = m_shown;
        m_previewedProgram.reset();
        m_preview->open(m_previewed, m_previewedProgram);

        m_pictures.clear();
        m_pictures.request(m_document.getMaterial());

        m_nodes->reset();
        m_shaderNodes->reset();
        showMode();
        compile();
        m_shownRevision.reset();
        showChanges();
    }

    void MaterialView::showChanges()
    {
        const bool picturesArrived = m_pictures.update();
        const bool compilerAnswered = m_shader.update();

        if(m_shownRevision == m_document.getRevision() && !picturesArrived && !compilerAnswered)
            return;

        m_shownRevision = m_document.getRevision();
        m_shown = m_shader.makeShown(m_document.getMaterial());
        m_pictures.request(m_document.getMaterial());

        if(isCustom() != m_shownCustom)
        {
            m_shaderNodes->reset();
            showMode();
            focusNodes();
        }

        if(isCustom())
            m_shaderNodes->update();
        else
            m_nodes->update();

        m_values->update();
        m_shaderValues->update();
        showCompiler();

        const bool hasChanges = m_document.hasChanges();
        m_save->setEnabled(hasChanges);
        m_save->setStyle(hasChanges ? ui::ButtonStyle::Accent : ui::ButtonStyle::Normal);
    }

    void MaterialView::showPanelSwitches()
    {
        for(const PanelSwitch& panelSwitch : m_switches)
            panelSwitch.box->setChecked(panelSwitch.panel->isOpen());
    }

    void MaterialView::showMode()
    {
        m_shownCustom = isCustom();
        m_nodes->setVisible(!m_shownCustom);
        m_shaderNodes->setVisible(m_shownCustom);
        m_compile->setVisible(m_shownCustom);

        if(m_shownCustom)
        {
            m_custom->setText("Back to normal material");
            m_custom->setTooltip("Removes all boxes and lines that you made. The material looks like it did before you turned it into a custom shader.");
        }
        else
        {
            m_custom->setText("Turn into custom shader");
            m_custom->setTooltip("Builds this material again out of boxes and lines that you can change. At first it looks exactly the same.\nFor now only the ball shows your boxes and lines, objects in the scene keep the normal look.");
        }

        showValues();
    }

    void MaterialView::showValues()
    {
        const bool showsBox = isCustom() && m_shaderNodes->getSelected() != engine::assets::ShaderGraph::k_surface;
        m_values->setVisible(!showsBox);
        m_shaderValues->setVisible(showsBox);

        if(showsBox)
            m_shaderValues->show(m_shaderNodes->getSelected());
        else
            m_values->show(isCustom() ? MaterialNode::Surface : m_nodes->getSelected());
    }

    void MaterialView::showCompiler()
    {
        const std::optional<engine::assets::ShaderGraph>& shader = m_document.getMaterial().shader;

        if(!shader)
            return;

        const MaterialShader::State state = m_shader.getState(*shader);
        const bool hasFailed = state == MaterialShader::State::Failed;

        m_shaderNodes->setFailed(hasFailed ? m_shader.getErrorNode() : std::nullopt);
        m_compile->setText(state == MaterialShader::State::Compiling ? "Compiling..." : "Compile");
        m_compile->setEnabled(hasFailed || state == MaterialShader::State::Changed);

        if(hasFailed)
        {
            m_compile->setStyle(ui::ButtonStyle::Danger);
            m_compile->setTooltip(std::format("This did not work. The ball keeps the last look that did.\n{}\nThe log has the whole message.", m_shader.getError()));
        }
        else if(state == MaterialShader::State::Changed)
        {
            m_compile->setStyle(ui::ButtonStyle::Accent);
            m_compile->setTooltip("Shows your new boxes and lines on the ball. Saving does it too.\nColors, numbers and other textures show at once, they do not need it.");
        }
        else
        {
            m_compile->setStyle(ui::ButtonStyle::Normal);
            m_compile->setTooltip("The ball shows all your boxes and lines");
        }
    }
} //namespace vlx::editor
