#include "editor_ui.hpp"

#include "vellumix/platform/input.hpp"
#include "vellumix/ui/menu.hpp"

#include <format>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_fontSize = 14.0f;
        constexpr float k_titleFontSize = 22.0f;
        constexpr const char* k_fixedSizeText = "Fixed viewport size";
    } //namespace

    std::unique_ptr<EditorUi> EditorUi::create(const EditorUiDesc& desc)
    {
        const float scale = desc.window.getContentScale();

        auto renderer = ui::UiRenderer::create(desc.device, desc.swapchain.getImageFormat());
        auto font = ui::Font::load(VLX_EDITOR_FONT_DIR "/Roboto-Medium.ttf", k_fontSize, scale);
        auto titleFont = ui::Font::load(VLX_EDITOR_FONT_DIR "/Roboto-Medium.ttf", k_titleFontSize, scale);

        if(!renderer || !font || !titleFont)
            return nullptr;

        return std::unique_ptr<EditorUi>(new EditorUi(desc, scale, std::move(renderer), std::move(font), std::move(titleFont)));
    }

    EditorUi::EditorUi(const EditorUiDesc& desc, float scale, std::unique_ptr<ui::UiRenderer> renderer, std::unique_ptr<ui::Font> font, std::unique_ptr<ui::Font> titleFont) : m_window(desc.window), m_history(desc.history), m_layoutFile(desc.layoutFile), m_scale(scale), m_renderer(std::move(renderer)), m_font(std::move(font)), m_titleFont(std::move(titleFont))
    {
        m_root.setFont(*m_font);
        m_root.setLayout({ui::Direction::Column});

        m_titleBar = &m_root.add<ui::TitleBar>(m_window);
        m_dock = &m_root.add<ui::DockArea>();
        m_dock->setStretch(1.0f);

        ui::MenuBar& bar = m_titleBar->getMenuBar();
        addPanels(desc);
        addFileMenu(bar, desc.document);
        addEditMenu(bar);
        addViewMenu(bar);
        m_dialogs.emplace(m_root, desc.document);

        loadLayout();
    }

    void EditorUi::addPanels(const EditorUiDesc& desc)
    {
        using ui::DockSide;

        constexpr float k_leftWidth = 260.0f;
        constexpr float k_rightWidth = 340.0f;
        constexpr float k_statsHeight = 250.0f;
        constexpr float k_browserHeight = 260.0f;

        ui::DockPanel& viewportPanel = m_dock->addPanel("Viewport");
        viewportPanel.setClosable(false);
        m_viewport = &viewportPanel.getContent().add<ViewportView>(desc.renderGraph, m_scale, desc.selection, desc.history, desc.settings);
        m_viewport->setStretch(1.0f);
        m_viewport->onPicked = [this](uint32_t x, uint32_t y, bool focuses)
        {
            if(onPicked)
                onPicked(x, y, focuses);
        };

        m_hierarchyPanel = &m_dock->addPanel("Hierarchy", DockSide::Left);
        m_hierarchyPanel->setSize({k_leftWidth, 0.0f});
        m_hierarchy = &m_hierarchyPanel->getContent().add<HierarchyView>(desc.selection, desc.models, desc.history);
        m_hierarchy->setStretch(1.0f);
        m_hierarchy->onFocusRequested = [this]
        {
            if(onFocusRequested)
                onFocusRequested();
        };

        m_inspectorPanel = &m_dock->addPanel("Inspector", DockSide::Right);
        m_inspectorPanel->setSize({k_rightWidth, 0.0f});
        m_inspector = &m_inspectorPanel->getContent().add<InspectorView>(desc.selection, desc.assets, desc.history);
        m_inspector->setStretch(1.0f);
        m_inspector->onNameChanged = [this](engine::Entity entity) { m_hierarchy->updateName(entity); };

        m_statsPanel = &m_dock->addPanel("Stats", DockSide::Bottom, *m_inspectorPanel);
        m_statsPanel->setSize({k_rightWidth, k_statsHeight});
        m_stats = &m_statsPanel->getContent().add<StatsView>(desc.stats, *m_titleFont);
        m_stats->setStretch(1.0f);

        m_browserPanel = &m_dock->addPanel("Content Browser", DockSide::Bottom, viewportPanel);
        m_browserPanel->setSize({0.0f, k_browserHeight});
        m_browser = &m_browserPanel->getContent().add<ContentBrowserView>(desc.assetDatabase, desc.document);
        m_browser->setStretch(1.0f);

        m_preferencesPanel = &m_dock->addPanel("Preferences", DockSide::Center, *m_inspectorPanel);
        m_preferences = &m_preferencesPanel->getContent().add<PreferencesView>(desc.settings, desc.swapchain);
        m_preferences->setStretch(1.0f);
        m_preferences->onDisplayChanged = [this]
        {
            if(onDisplayChanged)
                onDisplayChanged();
        };

        m_preferencesPanel->close();
    }

    void EditorUi::addFileMenu(ui::MenuBar& bar, SceneDocument& document)
    {
        m_fileMenu.emplace(m_root, bar.addMenu("File"), document);
        m_fileMenu->onStarting = [this] { finishEditing(); };
        m_fileMenu->onModelChosen = [this](const std::filesystem::path& path)
        {
            if(onModelChosen)
                onModelChosen(path);
        };
    }

    void EditorUi::addEditMenu(ui::MenuBar& bar)
    {
        using platform::Key;

        m_undo = &m_root.addAction("Undo", {Key::Z, {.control = true}});
        m_undo->onTriggered = [this] { m_history.undo(); };

        m_redo = &m_root.addAction("Redo", {Key::Y, {.control = true}});
        m_redo->addShortcut({Key::Z, {.control = true, .shift = true}});
        m_redo->onTriggered = [this] { m_history.redo(); };

        ui::Menu& edit = bar.addMenu("Edit");
        edit.addItem(*m_undo);
        edit.addItem(*m_redo);
        edit.addSeparator();
        addGizmoActions(edit);
        edit.addSeparator();
        edit.addItem(m_preferencesPanel->getToggleAction());
        edit.onOpening = [this]
        {
            m_undo->setText(m_history.canUndo() ? "Undo " + m_history.getUndoLabel() : "Undo");
            m_redo->setText(m_history.canRedo() ? "Redo " + m_history.getRedoLabel() : "Redo");
        };
    }

    void EditorUi::addGizmoActions(ui::Menu& menu)
    {
        using platform::Key;

        const auto addOperation = [&](Gizmo::Operation operation, std::string text, Key key)
        {
            ui::Action& action = m_root.addAction(std::move(text), {key});
            action.onTriggered = [this, operation]
            {
                m_viewport->getGizmo().setOperation(operation);
                showGizmoState();
            };

            m_gizmoOperations[static_cast<size_t>(operation)] = &action;
            menu.addItem(action);
        };

        addOperation(Gizmo::Operation::Move, "Move", Key::W);
        addOperation(Gizmo::Operation::Rotate, "Rotate", Key::E);
        addOperation(Gizmo::Operation::Scale, "Scale", Key::R);

        m_localAxes = &m_root.addAction("Local Axes", {Key::Q});
        m_localAxes->onTriggered = [this]
        {
            Gizmo& gizmo = m_viewport->getGizmo();
            gizmo.setLocal(!gizmo.isLocal());
            showGizmoState();
        };

        menu.addItem(*m_localAxes);
        showGizmoState();
    }

    void EditorUi::addViewMenu(ui::MenuBar& bar)
    {
        ui::Action& focus = m_root.addAction("Focus Selected", {platform::Key::F});
        focus.onTriggered = [this]
        {
            if(onFocusRequested)
                onFocusRequested();
        };

        ui::Action& reset = m_root.addAction("Reset Layout");
        reset.onTriggered = [this]
        {
            m_dock->loadLayout(m_defaultLayout);
            m_layoutFile.save(m_defaultLayout);
        };

        m_fixedSizeAction = &m_root.addAction(k_fixedSizeText);
        m_fixedSizeAction->setEnabled(false);
        m_fixedSizeAction->onTriggered = [this]
        {
            if(onFixedViewportSizeReset)
                onFixedViewportSizeReset();
        };

        ui::Menu& view = bar.addMenu("View");

        for(ui::DockPanel* panel : {m_hierarchyPanel, m_inspectorPanel, m_browserPanel, m_statsPanel})
            view.addItem(panel->getToggleAction());

        view.addSeparator();
        view.addItem(focus);
        view.addSeparator();
        view.addItem(reset);
        view.addItem(*m_fixedSizeAction);
    }

    void EditorUi::loadLayout()
    {
        m_defaultLayout = m_dock->saveLayout();

        if(const std::string saved = m_layoutFile.load(); !saved.empty())
            m_dock->loadLayout(saved);

        m_dock->onChanged = [this] { m_layoutFile.save(m_dock->saveLayout()); };
    }

    void EditorUi::showGizmoState()
    {
        const Gizmo& gizmo = m_viewport->getGizmo();

        for(size_t i = 0; i < m_gizmoOperations.size(); ++i)
            m_gizmoOperations[i]->setChecked(i == static_cast<size_t>(gizmo.getOperation()));

        m_localAxes->setChecked(gizmo.isLocal());
    }

    void EditorUi::setTitle(const std::string& title)
    {
        m_titleBar->setTitle(title);
    }

    void EditorUi::setProject(const project::Project* project)
    {
        m_browser->setProject(project);
    }

    void EditorUi::setViewport(graph::TargetHandle target)
    {
        m_viewport->setTarget(target);
    }

    void EditorUi::setFixedViewportSize(std::optional<gpu::Extent2D> size)
    {
        m_viewport->setFixedSize(size);
        m_fixedSizeAction->setText(size ? std::format("{} {} x {}", k_fixedSizeText, size->width, size->height) : k_fixedSizeText);
        m_fixedSizeAction->setChecked(size.has_value());
        m_fixedSizeAction->setEnabled(size.has_value());
    }

    void EditorUi::setCamera(const engine::Camera* camera)
    {
        m_viewport->setCamera(camera);
    }

    void EditorUi::setSceneRenderer(const engine::SceneRenderer* sceneRenderer)
    {
        m_preferences->setSceneRenderer(sceneRenderer);
    }

    bool EditorUi::isViewportHovered() const
    {
        return m_viewport->isHovered();
    }

    bool EditorUi::isInteracting() const
    {
        return m_window.getInput().isDown(platform::MouseButton::Left);
    }

    void EditorUi::finishEditing()
    {
        if(m_inspector->containsFocus())
            m_inspector->requestFocus();
    }

    void EditorUi::update()
    {
        const platform::Input& input = m_window.getInput();
        uint32_t width{0};
        uint32_t height{0};
        m_window.windowSize(width, height);
        m_root.setSize(math::Vec2(width, height) / m_scale);

        m_dialogs->update();
        m_undo->setEnabled(m_history.canUndo());
        m_redo->setEnabled(m_history.canRedo());

        m_titleBar->update(m_scale);
        updatePanels();
        m_root.handleInput(input, m_scale);

        if(input.wasPressed(platform::MouseButton::Right) && m_viewport->isHovered())
            m_viewport->requestFocus();

        if(!m_window.isFocused() || m_window.wasTitleBarPressed())
            m_root.closePopups();

        m_viewport->update();
        m_window.setCursorShape(m_root.getCurrentCursor());

        if(m_root.needsRedraw())
            m_root.draw(m_canvas);
    }

    void EditorUi::updatePanels()
    {
        if(m_hierarchyPanel->isVisible())
            m_hierarchy->update();

        if(m_inspectorPanel->isVisible())
            m_inspector->update();

        if(m_browserPanel->isVisible())
            m_browser->update();

        if(m_statsPanel->isVisible())
            m_stats->update();

        if(m_preferencesPanel->isVisible())
            m_preferences->update();
    }

    void EditorUi::render(gpu::CommandList& commands)
    {
        m_renderer->render(commands, m_canvas.getDrawData(), m_root.getSize());
    }
} //namespace vlx::editor
