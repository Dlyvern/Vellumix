#include "editor_ui.hpp"

#include "icons.hpp"

#include "engine/assets/model_data.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/platform/clipboard.hpp"
#include "vellumix/platform/file_dialog.hpp"
#include "vellumix/platform/input.hpp"
#include "vellumix/platform/process.hpp"
#include "vellumix/ui/menu.hpp"
#include "vellumix/ui/theme.hpp"

#include <algorithm>
#include <format>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_fontSize = 14.0f;
        constexpr float k_titleFontSize = 22.0f;
        constexpr const char* k_fixedSizeText = "Fixed viewport size";
        constexpr ui::Color k_playColor = ui::Color::fromHex(0xa98ceb);
        constexpr ui::Color k_playColorHovered = ui::Color::fromHex(0xbca5f1);
        constexpr ui::Color k_playColorPressed = ui::Color::fromHex(0x9276d3);
        constexpr ui::Color k_playColorDim = ui::Color::fromHex(0x5a4b80);
    } //namespace

    std::unique_ptr<EditorUi> EditorUi::create(const EditorUiDesc& desc)
    {
        const float scale = desc.window.getContentScale();

        auto renderer = ui::UiRenderer::create(desc.device, desc.swapchain.getImageFormat());
        auto font = ui::Font::load(ui::Font::getDefaultPath(), k_fontSize, scale);
        auto titleFont = ui::Font::load(ui::Font::getDefaultPath(), k_titleFontSize, scale);

        if(!renderer || !font || !titleFont)
            return nullptr;

        return std::unique_ptr<EditorUi>(new EditorUi(desc, scale, std::move(renderer), std::move(font), std::move(titleFont)));
    }

    EditorUi::EditorUi(const EditorUiDesc& desc, float scale, std::unique_ptr<ui::UiRenderer> renderer, std::unique_ptr<ui::Font> font, std::unique_ptr<ui::Font> titleFont) : m_window(desc.window), m_models(desc.models), m_assetDatabase(desc.assetDatabase), m_selection(desc.selection), m_history(desc.history), m_probeFill(desc.probeFill), m_settings(desc.settings), m_layoutFile(desc.layoutFile), m_scale(scale), m_renderer(std::move(renderer)), m_font(std::move(font)), m_titleFont(std::move(titleFont)), m_pictures(desc.threadPool, desc.assetDatabase), m_materialCompiler(desc.threadPool, platform::getExecutableDirectory() / "shader_sources"), m_pictureDrawer(desc.device, desc.threadPool, desc.assetDatabase, m_materialCompiler, m_pictures)
    {
        m_root.setFont(*m_font);
        m_root.setLayout({ui::Direction::Column});

        m_titleBar = &m_root.add<ui::TitleBar>(m_window);
        m_dock = &m_root.add<ui::DockArea>();
        m_dock->setStretch(1.0f);

        ui::MenuBar& bar = m_titleBar->getMenuBar();
        addPlayActions();
        addPanels(desc);
        addFileMenu(bar, desc.document);
        addEditMenu(bar);
        addViewMenu(bar);
        addPlayMenu(bar);
        m_importDialog = &m_root.add<ImportDialog>(desc.models, desc.assetDatabase);
        m_newMaterialDialog = &m_root.add<NewMaterialDialog>(desc.assetDatabase);
        m_newMaterialDialog->onCreated = [this](const std::filesystem::path& material)
        {
            m_browser->showItem(material);
            m_materials->open(material);
        };

        m_buildGameDialog = &m_root.add<BuildGameDialog>(desc.threadPool, desc.assetDatabase, m_pictures, desc.document, desc.sceneShaders, desc.scripts);

        addScriptDialogs();
        addSettings(desc);
        m_dialogs.emplace(m_root, desc.document);

        m_closeDialog = &m_root.addAction(k_closeDialogText);
        m_closeDialog->setEnabled(false);
        m_closeDialog->onTriggered = [this]
        {
            if(ui::Dialog* dialog = m_root.findOpenDialog())
                dialog->cancel();
        };

        m_materialCompiler.onUnused = [&device = desc.device](const gpu::Shader& shader) { device.destroyPipelines(shader); };

        const PreviewDesc preview{desc.device, desc.threadPool, desc.assetDatabase, desc.settings, m_scale};
        m_materials.emplace(MaterialTabsDesc{preview, m_pictures, m_materialCompiler, desc.sceneShaders, m_root, *m_dock, *m_viewportPanel});
        m_materials->onSaved = [this] { m_pictures.refresh(); };

        m_texture.emplace(TextureWindowDesc{desc.device, desc.threadPool, desc.assetDatabase, desc.models}, *m_dock, *m_viewportPanel);
        m_texture->onTextureChanged = [this]
        {
            m_materials->reloadTextures();
            m_pictures.refresh();
        };

        m_scriptErrors.emplace(*m_dock, *m_browserPanel);
        m_scriptErrors->onErrorClicked = [this](const BuildError& error)
        {
            if(onSourceRequested)
                onSourceRequested(m_project->getRoot() / core::fromUtf8(error.file), error.line);
        };

        loadLayout();
    }

    void EditorUi::addPlayActions()
    {
        using platform::Key;

        m_play = &m_root.addAction("Play", {Key::F5});
        m_play->setEnabled(false);
        m_play->onTriggered = [this]
        {
            if(onPlayToggled)
                onPlayToggled();
        };

        m_pause = &m_root.addAction("Pause", {Key::F6});
        m_pause->setEnabled(false);
        m_pause->onTriggered = [this]
        {
            if(onPauseToggled)
                onPauseToggled();
        };

        m_step = &m_root.addAction("Step", {Key::F10});
        m_step->setEnabled(false);
        m_step->onTriggered = [this]
        {
            if(onStepRequested)
                onStepRequested();
        };

        m_freeCamera = &m_root.addAction("Free Camera", {Key::Escape, {.shift = true}});
        m_freeCamera->setEnabled(false);
        m_freeCamera->onTriggered = [this] { setInputTarget(hasFreeCamera() ? InputTarget::Game : InputTarget::FreeCamera); };

        m_newScript = &m_root.addAction("New Script...");
        m_newScript->setEnabled(false);
        m_newScript->onTriggered = [this] { askForNewScript(false); };

        m_openVsCode = &m_root.addAction("Open Project in VS Code");
        m_openVsCode->setEnabled(false);
        m_openVsCode->onTriggered = [this]
        {
            if(onVsCodeRequested)
                onVsCodeRequested();
        };

        m_buildScripts = &m_root.addAction("Build Scripts", {Key::B, {.control = true, .shift = true}});
        m_buildScripts->setEnabled(false);
        m_buildScripts->onTriggered = [this]
        {
            m_scriptState.reset();

            if(onScriptsBuildRequested)
                onScriptsBuildRequested();
        };
    }

    void EditorUi::addPlayBar(ui::Widget& content)
    {
        constexpr float k_gap = 4.0f;
        constexpr float k_viewModeWidth = 130.0f;

        ui::Theme theme = m_root.getTheme();
        theme.accent = k_playColor;
        theme.accentHovered = k_playColorHovered;
        theme.accentPressed = k_playColorPressed;

        ui::Widget& bar = content.add<ui::Widget>();
        bar.setLayout({ui::Direction::Row, k_gap, math::Vec2(k_gap)});
        bar.setTheme(theme);

        const auto addButton = [&bar](ui::Action& action, ui::IconFunction icon)
        {
            ui::Button& button = bar.add<ui::Button>("");
            button.setIcon(icon);
            button.setTooltip(std::format("{} ({})", action.getText(), action.getShortcutText()));
            button.setEnabled(false);
            button.onClicked = [&action] { action.trigger(); };
            return &button;
        };

        ui::Widget& left = bar.add<ui::Widget>();
        left.setLayout({ui::Direction::Row, k_gap, math::Vec2(k_gap, 0.0f), ui::Align::Center});
        left.setStretch(1.0f);

        m_inputLabel = &left.add<ui::Label>("");
        m_inputLabel->setElide(ui::Elide::End);
        m_inputLabel->setStretch(1.0f);
        m_inputLabel->setTooltip("Who gets the keyboard, mouse and gamepad while the scene plays.\nA click on a panel gives them to the editor, a click into the picture gives them back to the game.\nFree camera = fly around and edit without moving the camera of the game.");

        m_playButton = addButton(*m_play, icons::drawPlay);
        m_pauseButton = addButton(*m_pause, icons::drawPause);
        m_stepButton = addButton(*m_step, icons::drawStep);

        ui::Widget& right = bar.add<ui::Widget>();
        right.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});
        right.setStretch(1.0f);

        m_scriptStatus = &right.add<ScriptStatus>();
        m_scriptStatus->setStretch(1.0f);
        m_scriptStatus->onErrorsClicked = [this] { showScriptErrors(); };

        m_viewMode = &right.add<ui::ComboBox>();
        m_viewMode->setTheme(m_root.getTheme());
        m_viewMode->setItems({"Lit", "Base color", "Normal", "Roughness", "Metallic", "Occlusion", "Cascades", "Light count", "Emissive", "Motion", "Reflections", "Mirror rays", "Bounced light", "Contact shadows", "Texture detail", "Local exposure"});
        m_viewMode->setSize({k_viewModeWidth, 0.0f});
        m_viewMode->setTooltip("What the viewport shows.\nOcclusion = the ambient occlusion alone.\nMotion = how far every pixel moved since the last frame, red sideways, green up and down.\nReflections = only the light that surfaces mirror.\nMirror rays = what the mirrored rays found, at full brightness. Black = nothing found.\nBounced light = the light that comes from other things in the picture, without the colour of the surface it falls on.\nContact shadows = only the fine sun shadows where things touch.\nTexture detail = green where the textures are as sharp as the picture can show, yellow and red where sharper ones are still being loaded.\nLocal exposure = how bright the area around every pixel is. Orange = made darker, blue = made brighter.");
        m_viewMode->onSelected = [this](size_t index) { m_settings.debugView = static_cast<engine::DebugView>(index); };
    }

    void EditorUi::addSettings(const EditorUiDesc& desc)
    {
        m_settingsDialog = &m_root.add<SettingsDialog>(desc.settings, desc.settingsLayers, desc.device, desc.swapchain, *m_font, *m_titleFont);
        m_settingsDialog->onDisplayChanged = [this]
        {
            if(onDisplayChanged)
                onDisplayChanged();
        };

        m_settingsDialog->onChanged = [this]
        {
            if(onSettingsChanged)
                onSettingsChanged();
        };

        m_settingsDialog->onRestartNeeded = [this](const std::string& gpu)
        {
            m_restartDialog->setText(std::format("The editor has to start again to use the {}.\nYour scene is opened again.", gpu));
            m_restartDialog->open();
        };

        m_restartDialog = &m_root.add<ui::Dialog>("Restart the editor?");
        m_restartDialog->onCancelled = [this] { m_restartDialog->close(); };
        m_restartDialog->addButton("Later").onClicked = m_restartDialog->onCancelled;
        m_restartDialog->addButton("Restart now").onClicked = [this]
        {
            m_restartDialog->close();
            m_settingsDialog->close();

            if(onRestartRequested)
                onRestartRequested();
        };
    }

    void EditorUi::addPanels(const EditorUiDesc& desc)
    {
        using ui::DockSide;

        constexpr float k_leftWidth = 260.0f;
        constexpr float k_rightWidth = 340.0f;
        constexpr float k_statsHeight = 250.0f;
        constexpr float k_browserHeight = 260.0f;

        m_viewportPanel = &m_dock->addPanel("Viewport");
        m_viewportPanel->setClosable(false);
        addPlayBar(m_viewportPanel->getContent());
        m_viewport = &m_viewportPanel->getContent().add<ViewportView>(desc.renderGraph, m_scale, desc.selection, desc.history, desc.decalPlacer, desc.settings);
        m_viewport->setStretch(1.0f);
        m_viewport->onPicked = [this](uint32_t x, uint32_t y, bool focuses)
        {
            if(onPicked)
                onPicked(x, y, focuses);
        };

        m_viewport->isEditorKey = [this](const ui::KeyEvent& event)
        {
            const ui::Shortcut shortcut{event.key, {.control = event.control, .shift = event.shift}};
            const std::array actions{m_play, m_pause, m_step, m_freeCamera};
            return std::ranges::any_of(actions, [&shortcut](const ui::Action* action) { return action->hasShortcut(shortcut); });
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
        m_inspector = &m_inspectorPanel->getContent().add<InspectorView>(desc.selection, desc.assets, desc.models, desc.assetDatabase, m_pictures, desc.scripts, desc.history, desc.probeFill);
        m_inspector->setStretch(1.0f);
        m_inspector->onNameChanged = [this](engine::Entity entity) { m_hierarchy->updateName(entity); };
        m_inspector->onMaterialOpened = [this](const std::filesystem::path& path) { m_materials->open(path); };

        m_statsPanel = &m_dock->addPanel("Stats", DockSide::Bottom, *m_inspectorPanel);
        m_statsPanel->setSize({k_rightWidth, k_statsHeight});
        m_stats = &m_statsPanel->getContent().add<StatsView>(desc.stats, *m_titleFont);
        m_stats->setStretch(1.0f);

        m_browserPanel = &m_dock->addPanel("Content Browser", DockSide::Bottom, *m_viewportPanel);
        m_browserPanel->setSize({0.0f, k_browserHeight});
        m_browser = &m_browserPanel->getContent().add<ContentBrowserView>(desc.assetDatabase, desc.models, desc.document, m_pictures);
        m_browser->setStretch(1.0f);
        m_browser->onImportRequested = [this](const std::filesystem::path& folder) { m_importFolder = folder; };
        m_browser->onImportSettingsRequested = [this](const std::filesystem::path& path) { m_importDialog->show(path); };
        m_browser->onModelChosen = [this](const std::filesystem::path& path) { addToScene(path); };
        m_browser->onMaterialChosen = [this](const std::filesystem::path& path) { m_materials->open(path); };
        m_browser->onNewMaterialRequested = [this](const std::filesystem::path& folder) { m_newMaterialDialog->show(folder); };
        m_browser->onChildMaterialRequested = [this](const std::filesystem::path& parent) { m_newMaterialDialog->showForChild(parent); };
        m_browser->onTextureChosen = [this](const std::filesystem::path& path) { m_texture->open(path); };
        m_browser->setNewScriptAction(*m_newScript);
        m_browser->onScriptChosen = [this](const std::filesystem::path& path)
        {
            if(onSourceRequested)
                onSourceRequested(path, 0);
        };

        m_browser->onShowInFolderRequested = [this](const std::filesystem::path& path)
        {
            if(onShowInFolderRequested)
                onShowInFolderRequested(path);
        };

        m_worldPanel = &m_dock->addPanel("World Map", DockSide::Center, *m_browserPanel);
        m_worldMap = &m_worldPanel->getContent().add<WorldMapView>(desc.document, desc.assets, desc.models, desc.history);
        m_worldMap->setStretch(1.0f);
        m_worldMap->onVisited = [this](math::Vec2 world)
        {
            if(onVisited)
                onVisited(world);
        };

        desc.models.onFailed = [this](const std::filesystem::path& path) { m_viewport->getLoadingNotice().addFailure(path); };
    }

    void EditorUi::addToScene(const std::filesystem::path& model)
    {
        if(ImportDialog::needsImport(model))
            m_importDialog->importModel(model, {}, onModelChosen);
        else if(onModelChosen)
            onModelChosen(model);
    }

    void EditorUi::chooseImport(const std::filesystem::path& folder)
    {
        const std::span<const std::string_view> extensions = engine::assets::getSupportedModelExtensions();

        platform::FileDialog dialog("Import a model");
        dialog.setFileType("Models", {extensions.begin(), extensions.end()});

        if(const std::optional<std::filesystem::path> file = dialog.open(m_window))
            importFile(*file, folder);
    }

    void EditorUi::importFile(const std::filesystem::path& file, const std::filesystem::path& folder)
    {
        const std::filesystem::path& root = m_assetDatabase.getRoot();

        std::error_code error;
        const std::filesystem::path relative = std::filesystem::relative(file, root, error);

        if(error || relative.empty() || *relative.begin() == "..")
        {
            m_importDialog->importModel(file, folder, [this](const std::filesystem::path& model) { m_browser->showItem(model.parent_path()); });
            return;
        }

        const std::filesystem::path model = root / relative;
        m_assetDatabase.scan(root);
        m_browser->showItem(model);
        m_importDialog->show(model);
    }

    void EditorUi::addFileMenu(ui::MenuBar& bar, SceneDocument& document)
    {
        ui::Menu& file = bar.addMenu("File");
        m_fileMenu.emplace(m_root, file, document);
        m_fileMenu->onStarting = [this] { finishEditing(); };

        m_saveMaterial = &m_root.addAction("Save Material");
        m_saveMaterial->setEnabled(false);
        m_saveMaterial->onTriggered = [this] { m_materials->saveActive(); };

        m_buildGame = &m_root.addAction("Build Game...");
        m_buildGame->setEnabled(false);
        m_buildGame->onTriggered = [this]
        {
            finishEditing();
            m_buildGameDialog->show(*m_project);
        };

        file.addSeparator();
        file.addItem(*m_saveMaterial);
        file.addSeparator();
        file.addItem(*m_buildGame);
    }

    void EditorUi::addEditMenu(ui::MenuBar& bar)
    {
        using platform::Key;

        m_undo = &m_root.addAction("Undo", {Key::Z, {.control = true}});
        m_undo->onTriggered = [this] { getActiveHistory().undo(); };

        m_redo = &m_root.addAction("Redo", {Key::Y, {.control = true}});
        m_redo->addShortcut({Key::Z, {.control = true, .shift = true}});
        m_redo->onTriggered = [this] { getActiveHistory().redo(); };

        ui::Action& settings = m_root.addAction("Settings...", {Key::Comma, {.control = true}});
        settings.onTriggered = [this]
        {
            finishEditing();
            m_settingsDialog->show();
        };

        ui::Menu& edit = bar.addMenu("Edit");
        edit.addItem(*m_undo);
        edit.addItem(*m_redo);
        edit.addSeparator();
        addGizmoActions(edit);
        edit.addSeparator();
        edit.addItem(settings);
        edit.onOpening = [this]
        {
            const history::History& history = getActiveHistory();
            m_undo->setText(history.canUndo() ? "Undo " + history.getUndoLabel() : "Undo");
            m_redo->setText(history.canRedo() ? "Redo " + history.getRedoLabel() : "Redo");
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

        for(ui::DockPanel* panel : {m_hierarchyPanel, m_inspectorPanel, m_browserPanel, m_worldPanel, m_statsPanel})
            view.addItem(panel->getToggleAction());

        view.addSeparator();
        view.addItem(focus);
        view.addSeparator();
        view.addItem(reset);
        view.addItem(*m_fixedSizeAction);
    }

    void EditorUi::addPlayMenu(ui::MenuBar& bar)
    {
        ui::Menu& play = bar.addMenu("Play");
        play.addItem(*m_play);
        play.addItem(*m_pause);
        play.addItem(*m_step);
        play.addSeparator();
        play.addItem(*m_freeCamera);
        play.addSeparator();
        play.addItem(*m_newScript);
        play.addItem(*m_openVsCode);
        play.addItem(*m_buildScripts);
    }

    void EditorUi::addScriptDialogs()
    {
        constexpr float k_width = 520.0f;

        m_newScriptDialog = &m_root.add<NewScriptDialog>();

        m_missingLinesDialog = &m_root.add<ui::Dialog>("Lines are missing");
        m_missingLinesDialog->setWidth(k_width);
        m_missingLinesDialog->addButton("Copy Lines").onClicked = [this] { platform::setClipboardText(m_missingLines); };
        m_missingLinesDialog->addButton("OK").onClicked = [this] { m_missingLinesDialog->close(); };
    }

    void EditorUi::loadLayout()
    {
        m_defaultLayout = m_dock->saveLayout();

        if(const std::string saved = m_layoutFile.load(); !saved.empty() && m_dock->loadLayout(saved))
        {
            if(saved.find(m_worldPanel->getName()) == std::string::npos)
                m_dock->movePanel(*m_worldPanel, ui::DockSide::Center, *m_browserPanel);
        }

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

    void EditorUi::setProject(project::Project* project)
    {
        m_pictures.clear();
        m_pictureDrawer.clear();
        m_browser->setProject(project);
        m_project = project;
        m_buildGame->setEnabled(project != nullptr);
        m_newScript->setEnabled(project != nullptr);
        m_openVsCode->setEnabled(project && m_vsCodeInstalled);
        m_inspector->onNewScriptRequested = nullptr;

        if(project)
            m_inspector->onNewScriptRequested = [this] { askForNewScript(true); };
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
        m_worldMap->setCamera(camera);
    }

    void EditorUi::setSceneRenderer(const engine::SceneRenderer* sceneRenderer)
    {
        m_settingsDialog->setSceneRenderer(sceneRenderer);
    }

    void EditorUi::setPipelines(const engine::Pipelines* pipelines)
    {
        m_pipelines = pipelines;
    }

    void EditorUi::setPlayState(PlayState state)
    {
        if(state == m_playState)
            return;

        const bool playing = state != PlayState::Stopped;
        const bool paused = state == PlayState::Paused;

        if(playing && m_playState == PlayState::Stopped)
            m_viewportPanel->open();

        m_playState = state;

        m_play->setText(playing ? "Stop" : "Play");
        m_play->setEnabled(true);
        m_pause->setEnabled(playing);
        m_pause->setChecked(paused);
        m_step->setEnabled(playing);

        m_playButton->setIcon(playing ? icons::drawStop : icons::drawPlay);
        m_playButton->setStyle(playing && !paused ? ui::ButtonStyle::Accent : ui::ButtonStyle::Normal);
        m_playButton->setTooltip(std::format("{} ({})", m_play->getText(), m_play->getShortcutText()));
        m_playButton->setEnabled(true);
        m_pauseButton->setStyle(paused ? ui::ButtonStyle::Accent : ui::ButtonStyle::Normal);
        m_pauseButton->setEnabled(playing);
        m_stepButton->setEnabled(playing);

        m_inspector->setScriptsLocked(playing);
        m_newScript->setEnabled(m_project && !playing);
        m_freeCamera->setEnabled(playing);

        if(!paused)
            setInputTarget(playing ? InputTarget::Game : InputTarget::FreeCamera);
    }

    void EditorUi::setPlayedWorld(const engine::PlayedWorld* playedWorld)
    {
        m_worldMap->setPlayedWorld(playedWorld);
    }

    void EditorUi::setScripts(const ProjectScripts* scripts)
    {
        m_scripts = scripts;
        m_scriptState.reset();
        m_buildGameDialog->setScripts(scripts);
    }

    void EditorUi::setVsCodeInstalled(bool installed)
    {
        m_vsCodeInstalled = installed;
        m_openVsCode->setText(installed ? "Open Project in VS Code" : "Open Project in VS Code (not installed)");
        m_openVsCode->setEnabled(m_project && installed);
    }

    void EditorUi::showScriptErrors()
    {
        m_scriptErrors->show(m_scripts->getErrors());
    }

    void EditorUi::refreshContentBrowser()
    {
        m_browser->refresh();
    }

    void EditorUi::updateScripts()
    {
        using State = ProjectScripts::State;

        if(!m_scripts || m_scripts->getState() == m_scriptState)
            return;

        const State state = m_scripts->getState();
        m_scriptState = state;

        m_buildScripts->setEnabled(state != State::None && state != State::Building);
        m_scriptStatus->show(*m_scripts);
        m_inspector->setScriptsBuilding(state == State::Building);

        if(state == State::Failed)
            showScriptErrors();
        else if(state != State::Building)
            m_scriptErrors->close();
    }

    void EditorUi::askForNewScript(bool addsToEntity)
    {
        finishEditing();

        m_newScriptDialog->onCreated = [this, addsToEntity](const NewScript::Created& script)
        {
            if(addsToEntity)
                m_inspector->addScript(script.name);

            m_browser->showItem(script.file);

            if(!script.missingInGame.empty() || !script.missingInBuild.empty())
                showMissingLines(script);

            if(onScriptCreated)
                onScriptCreated(script.file);
        };

        m_newScriptDialog->show(*m_project);
    }

    void EditorUi::showMissingLines(const NewScript::Created& script)
    {
        std::string text = std::format("{} was created, but the editor could not add it everywhere.", script.name);
        m_missingLines.clear();

        const auto add = [&](std::string_view place, const std::string& lines)
        {
            if(lines.empty())
                return;

            text += std::format("\n\n{}\n\n{}", place, lines);
            m_missingLines += m_missingLines.empty() ? lines : "\n" + lines;
        };

        add("In scripts/game.cpp, add the first line to the other includes and the second one to registerGame:", script.missingInGame);
        add("In CMakeLists.txt, add this file to vlx_add_game_library:", script.missingInBuild);

        m_missingLinesDialog->setText(std::move(text));
        m_missingLinesDialog->open();
    }

    void EditorUi::setInputTarget(InputTarget target)
    {
        const bool playing = m_playState != PlayState::Stopped;
        const bool gameInput = target == InputTarget::Game;

        m_inputTarget = target;
        m_viewport->setGameInput(gameInput);
        m_viewport->setEditable(hasFreeCamera());
        m_viewport->setFrameColor(playing ? std::optional(gameInput ? k_playColor : k_playColorDim) : std::nullopt);

        if(gameInput)
            m_viewport->requestFocus();

        m_freeCamera->setChecked(playing && hasFreeCamera());
        m_inputLabel->setVisible(playing);
        m_inputLabel->setStyle(gameInput ? ui::TextStyle::Accent : ui::TextStyle::Dim);

        if(target == InputTarget::Panels)
            m_inputLabel->setText("Input: Editor (click the picture)");
        else
            m_inputLabel->setText(std::format("{} ({})", gameInput ? "Input: Game" : "Free camera", m_freeCamera->getShortcutText()));
    }

    void EditorUi::updateInputTarget(const platform::Input& input)
    {
        const bool clicked = input.wasPressed(platform::MouseButton::Left) || input.wasPressed(platform::MouseButton::Right);
        const bool inPicture = m_viewport->isHovered();

        if(m_inputTarget == InputTarget::Game && ((clicked && !inPicture) || !m_viewport->containsFocus()))
            setInputTarget(InputTarget::Panels);

        if(m_inputTarget != InputTarget::Panels)
            return;

        if(!hasGameCamera())
            setInputTarget(InputTarget::FreeCamera);
        else if(clicked && inPicture)
            setInputTarget(InputTarget::Game);
    }

    bool EditorUi::hasGameCamera() const
    {
        engine::Scene* scene = m_selection.getScene();
        return scene && scene->getActiveCamera().isValid();
    }

    bool EditorUi::hasGameInput() const
    {
        return m_sendsGameInput;
    }

    bool EditorUi::hasFreeCamera() const
    {
        return m_inputTarget == InputTarget::FreeCamera;
    }

    bool EditorUi::isViewportVisible() const
    {
        return m_viewportPanel->isVisible();
    }

    bool EditorUi::isViewportHovered() const
    {
        return m_viewport->isHovered();
    }

    bool EditorUi::isInteracting() const
    {
        return m_window.getInput().isDown(platform::MouseButton::Left);
    }

    bool EditorUi::isEditingSelection() const
    {
        return m_viewport->getGizmo().isDragging() || m_inspector->containsFocus();
    }

    bool EditorUi::isSettingsOpen() const
    {
        return m_settingsDialog->isOpen();
    }

    void EditorUi::finishEditing()
    {
        if(m_inspector->containsFocus())
            m_inspector->requestFocus();

        m_materials->finishEditing();
    }

    void EditorUi::askToSaveMaterials(std::function<void()> onAnswered)
    {
        m_materials->askToSave(std::move(onAnswered));
    }

    bool EditorUi::isAskingToSave() const
    {
        return m_materials->isAsking();
    }

    bool EditorUi::isDialogOpen()
    {
        return m_root.findOpenDialog() != nullptr;
    }

    bool EditorUi::isLoadingPictures() const
    {
        return m_pictures.isLoading();
    }

    std::vector<ui::Action*> EditorUi::getCommands() const
    {
        std::vector<ui::Action*> commands;

        for(const std::unique_ptr<ui::Action>& action : m_root.getActions())
            commands.push_back(action.get());

        for(const std::unique_ptr<ui::Action>& action : m_dock->getActions())
            commands.push_back(action.get());

        return commands;
    }

    const std::vector<ui::DockPanel*>& EditorUi::getPanels() const
    {
        return m_dock->getPanels();
    }

    ImageArea EditorUi::getPixelArea(const ui::Widget& widget) const
    {
        const math::Vec2 topLeft = glm::max(glm::floor(widget.getRootPosition() * m_scale), math::Vec2(0.0f));
        const math::Vec2 bottomRight = glm::max(glm::ceil((widget.getRootPosition() + widget.getSize()) * m_scale), topLeft);

        return {static_cast<uint32_t>(topLeft.x), static_cast<uint32_t>(topLeft.y), static_cast<uint32_t>(bottomRight.x - topLeft.x), static_cast<uint32_t>(bottomRight.y - topLeft.y)};
    }

    void EditorUi::update()
    {
        const bool gameLocksMouse = m_inputTarget == InputTarget::Game && m_window.getCursorMode() == platform::CursorMode::Locked;
        const platform::Input input = gameLocksMouse ? m_window.getInput().withoutMouse() : m_window.getInput();
        uint32_t width{0};
        uint32_t height{0};
        m_window.windowSize(width, height);
        m_root.setSize(math::Vec2(width, height) / m_scale);

        m_dialogs->update();
        m_titleBar->update(m_scale);
        updatePanels();
        updateActions();

        const bool hadGameInput = m_inputTarget == InputTarget::Game;
        m_root.handleInput(input, m_scale);
        updateInputTarget(input);
        collapseScenePanels();
        m_materials->endFrame(isInteracting());
        m_texture->endFrame(isInteracting());
        m_sendsGameInput = hadGameInput && m_inputTarget == InputTarget::Game;

        if(input.wasPressed(platform::MouseButton::Right) && m_viewport->isHovered())
            m_viewport->requestFocus();

        if(!m_window.isFocused() || m_window.wasTitleBarPressed())
            m_root.closePopups();

        m_viewport->update();
        m_window.setCursorShape(m_root.getCurrentCursor());

        if(m_root.needsRedraw())
            m_root.draw(m_canvas);

        if(const std::optional<std::filesystem::path> folder = std::exchange(m_importFolder, std::nullopt))
            chooseImport(*folder);
    }

    void EditorUi::updatePanels()
    {
        updateScripts();

        if(m_hierarchyPanel->isVisible())
            m_hierarchy->update();

        if(m_inspectorPanel->isVisible())
            m_inspector->update();

        LoadingNotice& loadingNotice = m_viewport->getLoadingNotice();
        loadingNotice.update(findProgress());

        m_materialCompiler.update();
        m_pictures.update();
        m_pictureDrawer.update();

        if(m_browserPanel->isVisible())
        {
            m_browser->update();
            m_browser->showProgress(loadingNotice.showsProgress());
        }

        if(m_worldPanel->isVisible())
            m_worldMap->update();

        if(m_statsPanel->isVisible())
            m_stats->update();

        m_materials->update(isInteracting());
        m_texture->update();
        m_importDialog->update();
        m_buildGameDialog->update();
        m_settingsDialog->update();

        if(const size_t view = static_cast<size_t>(m_settings.debugView); view != m_viewMode->getSelected())
            m_viewMode->setSelected(view);
    }

    std::optional<engine::LoadProgress> EditorUi::findProgress() const
    {
        if(m_models.isLoadingModels() || m_models.isSharpening())
            return m_models.getProgress();

        if(std::optional<engine::LoadProgress> fill = m_probeFill.getProgress())
            return fill;

        if(!m_pipelines || m_pipelines->getProgress().isFinished())
            return std::nullopt;

        const engine::PipelineProgress& progress = m_pipelines->getProgress();
        return engine::LoadProgress{.step = std::format("Compiling shaders: {} left", progress.getLeft()), .fraction = progress.getFraction()};
    }

    void EditorUi::updateActions()
    {
        const history::History& history = getActiveHistory();
        m_undo->setEnabled(history.canUndo());
        m_redo->setEnabled(history.canRedo());
        m_closeDialog->setEnabled(isDialogOpen());

        const bool editsMaterial = m_materials->getActive() != nullptr;

        if(editsMaterial == m_saveMaterial->isEnabled())
            return;

        constexpr ui::Shortcut k_save{platform::Key::S, {.control = true}};

        m_saveMaterial->setEnabled(editsMaterial);
        m_saveMaterial->setShortcut(editsMaterial ? k_save : ui::Shortcut{});
        m_fileMenu->setSaveShortcut(editsMaterial ? ui::Shortcut{} : k_save);
    }

    history::History& EditorUi::getActiveHistory()
    {
        MaterialDocument* material = m_materials->getActive();
        TextureDocument* texture = m_texture->getDocument();
        const bool coversViewport = m_texture->isVisible() && !m_viewportPanel->isVisible();

        if(texture && (m_texture->containsFocus() || (coversViewport && !material)))
            return texture->getHistory();

        return material ? material->getHistory() : m_history;
    }

    void EditorUi::collapseScenePanels()
    {
        const bool coversViewport = (m_materials->isVisible() || m_texture->isVisible()) && !m_viewportPanel->isVisible();

        for(ui::DockPanel* panel : {m_hierarchyPanel, m_inspectorPanel, m_statsPanel})
            panel->setCollapsed(coversViewport);
    }

    void EditorUi::renderPreviews(gpu::CommandList& commands)
    {
        m_materials->renderPreviews(commands);
        m_pictureDrawer.render(commands);
    }

    void EditorUi::render(gpu::CommandList& commands)
    {
        m_renderer->render(commands, m_canvas.getDrawData(), m_root.getSize());
    }
} //namespace vlx::editor
