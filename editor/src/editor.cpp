#include "editor.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/build_tools.hpp"
#include "vellumix/platform/open_folder.hpp"
#include "vellumix/platform/open_source_file.hpp"
#include "vellumix/platform/process.hpp"

#include <utility>

namespace vlx::editor
{
    std::unique_ptr<Editor> Editor::create(gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, platform::Window& window, engine::AssetStore& assets, engine::ModelLoader& models, engine::assets::AssetDatabase& assetDatabase, engine::FileStreamer& streamer, core::ThreadPool& threadPool, const engine::script::ScriptRegistry& scripts, engine::SettingsLayers& settingsLayers, std::filesystem::path layoutFile, std::filesystem::path areasFile)
    {
        auto editor = std::unique_ptr<Editor>(new Editor(window, device, swapchain, renderGraph, profiler, assets, models, assetDatabase, streamer, threadPool, settingsLayers, std::move(areasFile)));

        editor->m_ui = EditorUi::create({device, swapchain, window, renderGraph, assets, models, assetDatabase, threadPool, scripts, editor->m_selection, editor->m_decalPlacer, editor->m_history, editor->m_document, editor->m_probeFill, editor->m_sceneShaders, editor->m_settings, settingsLayers, editor->m_statsData, std::move(layoutFile)});

        if(!editor->m_ui)
            return nullptr;

        editor->connectUi();
        editor->applyDisplaySettings();

        return editor;
    }

    Editor::Editor(platform::Window& window, gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, engine::AssetStore& assets, engine::ModelLoader& models, engine::assets::AssetDatabase& assetDatabase, engine::FileStreamer& streamer, core::ThreadPool& threadPool, engine::SettingsLayers& settingsLayers, std::filesystem::path areasFile) : m_window(window), m_assets(assets), m_models(models), m_assetDatabase(assetDatabase), m_swapchain(swapchain), m_renderGraph(renderGraph), m_profiler(profiler), m_settingsLayers(settingsLayers), m_settings{settingsLayers.getSettings()}, m_decalPlacer(m_selection, assets, models, assetDatabase), m_statsData(device, renderGraph, profiler, models), m_document(assets, models, assetDatabase, streamer, threadPool, std::move(areasFile)), m_probeFill(models, m_document), m_sceneShaders(threadPool, platform::getExecutableDirectory() / "shader_sources", assetDatabase, assets.getPrograms()), m_vsCode(platform::findVsCode(), platform::getExecutableDirectory() / "sdk")
    {
        m_sceneShaders.onReady = [this](const std::filesystem::path& material) { m_models.reloadMaterial(material); };
        m_sceneShaders.onUnused = [&device](const gpu::Shader& shader) { device.destroyPipelines(shader); };
    }

    Editor::~Editor()
    {
        m_probeFill.stop();
        saveLightProbes();

        if(m_settingsChanged)
            m_settingsLayers.save();
    }

    void Editor::connectUi()
    {
        m_ui->onFixedViewportSizeReset = [this] { setFixedViewportSize(std::nullopt); };
        m_ui->onDisplayChanged = [this] { applyDisplaySettings(); };
        m_ui->onSettingsChanged = [this] { m_settingsChanged = true; };
        m_ui->onRestartRequested = [this] { requestRestart(); };
        m_ui->onFocusRequested = [this] { m_focusRequested = true; };
        m_ui->onModelChosen = [this](const std::filesystem::path& path) { addChosenModel(path); };
        m_ui->onVisited = [this](math::Vec2 world) { visit(world); };
        m_ui->onPicked = [this](uint32_t x, uint32_t y, bool focuses)
        {
            m_pickRequest = PickRequest{x, y};
            m_focusAfterPick = focuses;
        };
        m_ui->onPlayToggled = [this] { m_playToggled = true; };
        m_ui->onPauseToggled = [this]
        {
            if(m_playSession)
                m_playSession->togglePause();
        };
        m_ui->onStepRequested = [this]
        {
            if(m_playSession)
                m_playSession->step();
        };
        m_ui->onScriptsBuildRequested = [this]
        {
            if(m_scripts)
                m_scripts->build();
        };
        m_ui->onScriptCreated = [this](const std::filesystem::path& file)
        {
            if(m_scripts)
                m_scripts->buildChanges();

            openSource(file);
        };
        m_ui->onSourceRequested = [this](const std::filesystem::path& file, uint32_t line) { openSource(file, line); };
        m_ui->onShowInFolderRequested = [this](const std::filesystem::path& file)
        {
            if(m_window.isVisible())
                platform::showInFolder(file);
        };
        m_ui->onVsCodeRequested = [this]
        {
            if(m_project && m_window.isVisible())
                m_vsCode.open(m_project->getRoot());
        };
        m_ui->setVsCodeInstalled(m_vsCode.isInstalled());
    }

    void Editor::openSource(const std::filesystem::path& file, uint32_t line)
    {
        using engine::CodeEditor;

        if(!m_project || !m_window.isVisible())
            return;

        if(m_settings.codeEditor != CodeEditor::System && m_vsCode.open(m_project->getRoot(), file, line))
            return;

        if(m_settings.codeEditor == CodeEditor::VsCode)
            VLX_WARN("VS Code could not be started, {} is opened with the program this computer uses for .cpp files", core::toUtf8(file));

        platform::openSourceFile(file);
    }

    const EditorSettings& Editor::getSettings() const
    {
        return m_settings;
    }

    void Editor::setSettings(const EditorSettings& settings)
    {
        const bool vsyncChanged = settings.vsync != m_settings.vsync;
        m_settings = settings;

        if(vsyncChanged)
            applyDisplaySettings();
    }

    void Editor::setExposure(float ev100)
    {
        m_settings.exposure = ev100;
    }

    engine::Scene* Editor::getScene() const
    {
        return m_selection.getScene();
    }

    SceneDocument& Editor::getDocument()
    {
        return m_document;
    }

    const SceneDocument& Editor::getDocument() const
    {
        return m_document;
    }

    history::History& Editor::getHistory()
    {
        return m_history;
    }

    LightProbeFill& Editor::getLightProbeFill()
    {
        return m_probeFill;
    }

    DecalPlacer& Editor::getDecalPlacer()
    {
        return m_decalPlacer;
    }

    EditorUi& Editor::getUi()
    {
        return *m_ui;
    }

    void Editor::applyDisplaySettings()
    {
        m_statsData.resetFrameTimes();

        if(m_settings.vsync)
        {
            m_swapchain.setPresentMode(gpu::PresentMode::Fifo);
            return;
        }

        const bool mailbox = m_swapchain.isPresentModeSupported(gpu::PresentMode::Mailbox);
        m_swapchain.setPresentMode(mailbox ? gpu::PresentMode::Mailbox : gpu::PresentMode::Immediate);
    }

    void Editor::setScene(engine::Scene* scene)
    {
        m_selection.clear();
        switchScene(scene);
        m_history.clear();
        m_document.setScene(scene);
        m_models.setOpenScenes({scene});
    }

    void Editor::setProject(project::Project* project)
    {
        m_project = project;
        m_document.setProject(project);
        m_ui->setProject(project);
        m_models.removeOutdatedImports();
    }

    void Editor::addChosenModel(const std::filesystem::path& path)
    {
        importModel(path, [this, selected = m_selection.getEntity()](engine::Entity model)
        {
            const bool isStillFree = m_selection.getEntity() == selected && !m_ui->isEditingSelection();

            if(isStillFree && model.getScene() == getScene())
                m_selection.select(model);
        });
    }

    bool Editor::importModel(const std::filesystem::path& path)
    {
        return importModel(path, {});
    }

    bool Editor::importModel(const std::filesystem::path& path, engine::ModelLoader::AddedCallback onAdded)
    {
        engine::Scene* scene = getScene();

        if(!scene)
        {
            VLX_WARN("No scene to import {} into", core::toUtf8(path));
            return false;
        }

        if(isPlaying())
        {
            VLX_WARN("Stop playing before importing {}", core::toUtf8(path));
            return false;
        }

        m_models.addToScene(*scene, path, std::move(onAdded));
        return true;
    }

    void Editor::sharpenTextures()
    {
        m_models.sharpenTextures();
    }

    bool Editor::isSharpeningTextures() const
    {
        return m_models.isSharpening();
    }

    bool Editor::isCompilingShaders() const
    {
        return m_sceneShaders.isCompiling() || m_assets.getRevision() != m_shaderRevision;
    }

    bool Editor::isBuildingScripts() const
    {
        return m_scripts && m_scripts->isBuilding();
    }

    bool Editor::isLoadingCells() const
    {
        const engine::PlayedWorld* world = getPlayedWorld();
        return world ? world->isBusy() : m_document.getCells().isBusy();
    }

    bool Editor::isLoadingFarVersions() const
    {
        const engine::FarWorld& farWorld = m_models.getFarWorld();
        return !farWorld.isComplete() || (farWorld.isUsed() && m_document.isMakingFarVersions());
    }

    bool Editor::isLoadingModels() const
    {
        return m_models.isLoading();
    }

    const engine::PlayedWorld* Editor::getPlayedWorld() const
    {
        return isPlaying() ? &m_playSession->getPlayedWorld() : nullptr;
    }

    bool Editor::arePipelinesReady() const
    {
        return !m_pipelines || m_pipelines->isReady();
    }

    const engine::TextureStreamingStats& Editor::getTextureStreamingStats() const
    {
        return m_models.getTextureStreamingStats();
    }

    void Editor::finishLoading()
    {
        m_models.finishLoading();
    }

    void Editor::openDefaultScene()
    {
        m_document.openDefaultScene();
        applySceneReplaced();
        updateTitle();
    }

    void Editor::openScene(const std::filesystem::path& path)
    {
        m_document.openNewScene();
        m_document.requestOpen(path);
        applySceneReplaced();
        updateTitle();
    }

    const std::filesystem::path& Editor::getScenePath() const
    {
        return m_document.getPath();
    }

    void Editor::clearScene()
    {
        m_document.openNewScene();
        applySceneReplaced();
        m_models.unloadAll();
        updateTitle();
    }

    bool Editor::hasUnsavedWork() const
    {
        return m_document.isDialogOpen() || m_document.isModified();
    }

    void Editor::requestQuit()
    {
        m_ui->finishEditing();
        m_ui->askToSaveMaterials([this] { m_document.requestQuit(); });

        if((m_ui->isAskingToSave() || m_document.isDialogOpen()) && m_window.isMinimized())
            m_window.restore();
    }

    void Editor::requestRestart()
    {
        m_ui->finishEditing();
        m_ui->askToSaveMaterials([this] { m_document.requestRestart(); });
    }

    bool Editor::isQuitting() const
    {
        return m_document.isQuitting();
    }

    bool Editor::isRestarting() const
    {
        return m_document.isRestarting();
    }

    bool Editor::isPlaying() const
    {
        return m_playSession && m_playSession->isPlaying();
    }

    bool Editor::hasGameInput() const
    {
        return isPlaying() && m_ui->hasGameInput();
    }

    const platform::Input& Editor::getGameInput() const
    {
        static const platform::Input s_none;
        return hasGameInput() ? m_window.getInput() : s_none;
    }

    engine::Entity Editor::getGameCamera() const
    {
        return isPlaying() && !m_ui->hasFreeCamera() ? getScene()->getActiveCamera() : engine::Entity();
    }

    void Editor::updatePlay()
    {
        if(!m_playSession)
            return;

        m_playSession->setWorldLoading(m_settings.world);

        if(std::exchange(m_playToggled, false))
        {
            if(isPlaying())
                togglePlay();
            else
                requestPlay();
        }

        if(m_playWanted && !isBuildingScripts())
        {
            m_playWanted = false;

            if(!m_scripts || m_scripts->canPlay())
            {
                togglePlay();
            }
            else
            {
                VLX_WARN("Play needs scripts without errors");
                m_ui->showScriptErrors();
            }
        }

        m_ui->setPlayState(m_playSession->getState());
        m_ui->setPlayedWorld(getPlayedWorld());
    }

    void Editor::requestPlay()
    {
        m_playWanted = !m_playWanted;

        if(m_playWanted && m_scripts)
            m_scripts->buildChanges();
    }

    void Editor::togglePlay()
    {
        m_ui->finishEditing();

        if(isPlaying())
        {
            m_playSession->stop();
            m_history = std::exchange(m_editHistory, {});
        }
        else
        {
            m_document.finishCells();
            updateCells();
            m_probeFill.stop();
            saveLightProbes();
            m_models.finishAdding();
            m_editHistory = std::exchange(m_history, {});
            m_playSession->start(m_document.getCells().findPlayedCells(), m_camera ? m_camera->getPosition() : math::Vec3(0.0f));
        }

        m_document.setLocked(isPlaying());

        if(m_scripts)
            m_scripts->setPlaying(isPlaying());
    }

    void Editor::updatePlayedWorld()
    {
        const engine::PlayedWorld* world = getPlayedWorld();

        if(world && std::exchange(m_playedRevision, world->getRevision()) != world->getRevision())
            removeLost();
    }

    void Editor::removeLost()
    {
        m_history.removeLost();

        if(!m_selection.getEntity().isValid())
            m_selection.clear();
    }

    void Editor::updateMouseLock()
    {
        const bool locked = hasGameInput() && m_playSession->wantsMouseLocked();

        if(locked == m_mouseLocked)
            return;

        m_mouseLocked = locked;
        m_window.setCursorMode(locked ? platform::CursorMode::Locked : platform::CursorMode::Normal);
    }

    void Editor::applySceneReplaced()
    {
        if(!m_document.takeSceneReplaced())
            return;

        m_selection.clear();
        m_history.clear();
        m_models.freeUnused();
        openLightProbes();
    }

    void Editor::updateCells()
    {
        m_document.updateCells();

        if(m_document.takeUnloaded())
        {
            removeLost();
            m_models.freeUnused();
        }
    }

    void Editor::visit(math::Vec2 world)
    {
        constexpr float k_radius = 32.0f;

        const math::Vec3 center(world.x, m_document.findGround(world), world.y);
        m_document.loadCells(m_document.findCells(center, SceneDocument::k_startRadius), center);
        m_visit = Visit{center, k_radius};
    }

    void Editor::openLightProbes()
    {
        if(!m_sceneRenderer)
            return;

        if(const std::optional<engine::assets::AssetId> scene = m_document.findSceneId())
            m_sceneRenderer->openProbeFile(m_assetDatabase.getCacheDirectory(), *scene);
        else
            m_sceneRenderer->closeProbeFile();
    }

    void Editor::saveLightProbes()
    {
        std::optional<engine::assets::AssetId> scene = m_document.takeSavedScene();

        if(m_probeFill.takeEnded())
        {
            VLX_INFO("Light probes: {}", m_probeFill.describe());
            scene = m_document.findSceneId();
        }

        if(scene && m_sceneRenderer && !isPlaying())
            m_sceneRenderer->saveProbeFile(m_assetDatabase.getCacheDirectory(), *scene);
    }

    void Editor::updateTitle()
    {
        std::string title = m_document.getTitle();

        if(title == m_title)
            return;

        m_title = std::move(title);
        m_window.setTitle(m_title);
        m_ui->setTitle(m_title);
    }

    void Editor::update()
    {
        const bool focused = m_window.isFocused();
        const bool gotFocus = focused && !m_wasFocused;
        m_statsData.tick(focused && m_wasFocused);

        core::CpuZone zone(m_profiler, "UI");

        if(gotFocus)
            m_ui->refreshContentBrowser();

        if(m_scripts)
        {
            if(gotFocus)
                m_scripts->buildChanges();

            m_scripts->update();
        }

        m_wasFocused = focused;

        m_ui->update();
        updatePlay();
        updateMouseLock();
        saveLightProbes();
        applySceneReplaced();
        updateCells();
        updatePlayedWorld();
        updateShaders();
        updateTitle();
        m_history.endFrame(m_ui->isInteracting());

        if(m_settingsChanged && !m_ui->isSettingsOpen())
        {
            m_settingsLayers.save();
            m_settingsChanged = false;
        }
    }

    void Editor::updateShaders()
    {
        const uint64_t revision = m_assets.getRevision();

        if(std::exchange(m_shaderRevision, revision) != revision)
        {
            SceneShaders::UsedShaders used;

            m_assets.eachMaterial([&used](engine::MaterialId, const engine::Material& material)
            {
                if(material.usesProgram() && material.source.isValid())
                    used.emplace(material.shader, material.source);
            });

            m_sceneShaders.setUsed(used);
        }

        m_sceneShaders.update();
    }

    void Editor::switchScene(engine::Scene* scene)
    {
        m_selection.setScene(scene);
        m_statsData.setScene(scene);

        if(!m_selection.getEntity().isValid())
            m_selection.clear();
    }

    void Editor::renderPreviews(gpu::CommandList& commands)
    {
        m_ui->renderPreviews(commands);
    }

    void Editor::render(gpu::CommandList& commands)
    {
        m_ui->render(commands);
    }

    bool Editor::isViewportVisible() const
    {
        return m_ui->isViewportVisible();
    }

    bool Editor::isViewportHovered() const
    {
        return m_ui->isViewportHovered();
    }

    engine::Entity Editor::getSelected() const
    {
        return m_selection.getEntity();
    }

    void Editor::setSelected(engine::Entity entity)
    {
        m_selection.select(entity);

        if(m_focusAfterPick && entity.isValid())
            m_focusRequested = true;

        m_focusAfterPick = false;
    }

    bool Editor::takeFocusRequest()
    {
        return std::exchange(m_focusRequested, false);
    }

    std::optional<Editor::Visit> Editor::takeVisit()
    {
        return std::exchange(m_visit, std::nullopt);
    }

    std::optional<WorldView> Editor::takeStartView()
    {
        return m_document.takeStartView();
    }

    std::optional<Editor::PickRequest> Editor::takePickRequest()
    {
        return std::exchange(m_pickRequest, std::nullopt);
    }

    void Editor::setViewport(graph::TargetHandle target)
    {
        m_viewport = target;
        m_ui->setViewport(target);
    }

    void Editor::setFixedViewportSize(std::optional<gpu::Extent2D> size)
    {
        m_ui->setFixedViewportSize(size);
    }

    gpu::Extent2D Editor::getViewportSize() const
    {
        return m_renderGraph.getExtent(m_viewport);
    }

    void Editor::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
        m_document.setCamera(camera);
        m_ui->setCamera(camera);
    }

    void Editor::setSceneRenderer(engine::SceneRenderer* sceneRenderer)
    {
        m_sceneRenderer = sceneRenderer;
        m_statsData.setSceneRenderer(sceneRenderer);
        m_probeFill.setSceneRenderer(sceneRenderer);
        m_ui->setSceneRenderer(sceneRenderer);
    }

    void Editor::setPipelines(engine::Pipelines* pipelines)
    {
        m_pipelines = pipelines;
        m_ui->setPipelines(pipelines);

        m_sceneShaders.canShow = [this](const engine::assets::MaterialFile& material, engine::ProgramId program)
        {
            return !m_pipelines || m_pipelines->prepare(material, program);
        };
    }

    void Editor::setPlaySession(PlaySession* session)
    {
        m_playSession = session;
    }

    void Editor::setScripts(ProjectScripts* scripts)
    {
        m_scripts = scripts;
        m_ui->setScripts(scripts);
    }
} //namespace vlx::editor
