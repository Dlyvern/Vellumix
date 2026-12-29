#include "material_view.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/action.hpp"
#include "vellumix/ui/canvas.hpp"

#include <utility>

namespace vlx::editor
{
    static constexpr math::Vec2 k_headerPadding(10.0f, 4.0f);

    MaterialView::MaterialView(const PreviewDesc& preview) : m_database(preview.database), m_pictures(preview.threadPool, preview.database, preview.scale)
    {
        setLayout({ui::Direction::Column});

        addHeader();

        m_error = &add<ui::Widget>();
        m_error->setLayout({ui::Direction::Column, 0.0f, k_headerPadding});
        m_error->add<ui::Label>("This material file could not be read. The log says why.").setStyle(ui::TextStyle::Warning);

        m_dock = &add<ui::DockArea>();
        m_dock->setStretch(1.0f);
        addPanels(preview);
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

    void MaterialView::focusNodes()
    {
        m_nodes->focus();
    }

    void MaterialView::showAllNodes()
    {
        m_nodes->showAll();
    }

    void MaterialView::finishEditing()
    {
        if(m_values->containsFocus())
            focusNodes();
    }

    void MaterialView::reloadTextures()
    {
        m_preview->setMaterial(m_previewed);
    }

    void MaterialView::update(bool interacting)
    {
        showChanges();

        engine::assets::MaterialFile material = m_document.getMaterial();

        if(interacting)
            material.alphaCutoff = m_previewed.alphaCutoff;

        if(material != m_previewed)
        {
            m_previewed = material;
            m_preview->setMaterial(m_previewed);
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

        m_path = &m_header->add<ui::Label>("");
        m_path->setStyle(ui::TextStyle::Dim);
        m_path->setElide(ui::Elide::Start);
        m_path->setStretch(1.0f);
    }

    void MaterialView::addPanels(const PreviewDesc& desc)
    {
        constexpr float k_previewWidth = 300.0f;
        constexpr float k_valuesWidth = 300.0f;
        constexpr math::Vec2 k_padding(8.0f);

        ui::DockPanel& nodes = m_dock->addPanel("Nodes");
        nodes.setClosable(false);
        m_nodes = &nodes.getContent().add<MaterialNodes>(m_document, m_database, m_pictures);
        m_nodes->setStretch(1.0f);
        m_nodes->onSelected = [this] { m_values->show(m_nodes->getSelected()); };

        m_previewPanel = &m_dock->addPanel("Preview", ui::DockSide::Left);
        m_previewPanel->setSize({k_previewWidth, 0.0f});
        m_previewPanel->getContent().setLayout({ui::Direction::Column, 0.0f, k_padding});
        m_preview = &m_previewPanel->getContent().add<PreviewView>(desc);
        m_preview->setStretch(1.0f);
        addPanelSwitch(*m_previewPanel, "Shows or hides the preview. While it is hidden it costs nothing.");

        ui::DockPanel& values = m_dock->addPanel("Values", ui::DockSide::Right);
        values.setSize({k_valuesWidth, 0.0f});
        values.getContent().setLayout({ui::Direction::Column, 0.0f, k_padding});
        m_values = &values.getContent().add<MaterialValues>(m_document, m_database, m_pictures);
        m_values->setStretch(1.0f);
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

        m_previewed = m_document.getMaterial();
        m_pictures.clear();
        m_pictures.request(m_previewed);
        m_preview->open(m_previewed);

        m_values->reset();
        m_nodes->reset();
        m_shownRevision.reset();
        showChanges();
    }

    void MaterialView::showChanges()
    {
        const bool picturesArrived = m_pictures.update();

        if(m_shownRevision == m_document.getRevision() && !picturesArrived)
            return;

        m_shownRevision = m_document.getRevision();
        m_pictures.request(m_document.getMaterial());
        m_nodes->update();
        m_values->update();

        const bool hasChanges = m_document.hasChanges();
        m_save->setEnabled(hasChanges);
        m_save->setStyle(hasChanges ? ui::ButtonStyle::Accent : ui::ButtonStyle::Normal);
    }

    void MaterialView::showPanelSwitches()
    {
        for(const PanelSwitch& panelSwitch : m_switches)
            panelSwitch.box->setChecked(panelSwitch.panel->isOpen());
    }
} //namespace vlx::editor
