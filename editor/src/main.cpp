#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/platform/diagnostics.hpp"
#include "vellumix/platform/frame_limiter.hpp"
#include "vellumix/platform/process.hpp"
#include "vellumix/platform/user_directory.hpp"
#include "vellumix/platform/window.hpp"

#include <algorithm>
#include <chrono>

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/input/input_map.hpp"
#include "engine/model_loader.hpp"
#include "engine/renderer.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/world.hpp"

#include "editor.hpp"
#include "editor_camera.hpp"
#include "entity_picker.hpp"
#include "loading_card.hpp"
#include "play_session.hpp"
#include "project_scripts.hpp"
#include "selection_outline.hpp"
#include "settings_files.hpp"
#include "surface_picker.hpp"
#include "tools/log_history.hpp"
#include "tools/remote_control.hpp"
#include "viewport_camera.hpp"
#include "viewport_capture.hpp"
#include "window_capture.hpp"

#include "vellumix/project/project.hpp"
#include "vellumix/remote/protocol.hpp"

#include <charconv>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
    struct Arguments
    {
        std::optional<std::filesystem::path> project;
        uint16_t port{vlx::remote::k_defaultPort};
        bool remote{true};
        bool focus{true};
        bool hidden{false};
        std::string gpu;
    };

    Arguments parseArguments(const std::vector<std::string>& texts)
    {
        Arguments arguments;

        for(size_t i = 0; i < texts.size(); ++i)
        {
            const std::string& argument = texts[i];

            if(argument == "--no-remote")
            {
                arguments.remote = false;
            }
            else if(argument == "--no-focus")
            {
                arguments.focus = false;
            }
            else if(argument == "--hidden")
            {
                arguments.hidden = true;
            }
            else if(argument == "--gpu")
            {
                arguments.gpu = ++i < texts.size() ? texts[i] : "";
            }
            else if(argument == "--port")
            {
                const std::string text = ++i < texts.size() ? texts[i] : "";
                uint16_t port = 0;
                const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), port);

                if(error == std::errc{} && end == text.data() + text.size() && port != 0)
                    arguments.port = port;
                else
                    VLX_WARN("Invalid port \"{}\", using {}", text, arguments.port);
            }
            else if(argument == "--project")
            {
                arguments.project = vlx::core::fromUtf8(++i < texts.size() ? texts[i] : "");
            }
            else
            {
                VLX_WARN("Unknown argument \"{}\"", argument);
            }
        }

        return arguments;
    }

    std::filesystem::path getLayoutFile(const Arguments& arguments)
    {
        const std::filesystem::path directory = vlx::platform::getUserConfigDirectory();

        if(arguments.hidden || directory.empty())
            return {};

        return directory / "Vellumix" / "Editor" / "layout.txt";
    }

    std::filesystem::path getAreasFile(const Arguments& arguments)
    {
        const std::filesystem::path directory = vlx::platform::getUserConfigDirectory();

        if(arguments.hidden || directory.empty())
            return {};

        return directory / "Vellumix" / "Editor" / "worlds.json";
    }

    std::filesystem::path getSettingsFile(const Arguments& arguments)
    {
        const std::filesystem::path directory = vlx::platform::getUserConfigDirectory();

        if(arguments.hidden || directory.empty())
            return {};

        return directory / "Vellumix" / "Editor" / "settings.ini";
    }

    std::filesystem::path getLogDirectory(const Arguments& arguments)
    {
        const std::filesystem::path directory = vlx::platform::getUserLogDirectory();

        if(directory.empty())
            return {};

        const std::filesystem::path logs = directory / "Vellumix" / "Editor" / "Logs";
        return arguments.hidden ? logs / "Hidden" : logs;
    }
} //namespace

struct Restart
{
    bool wanted{false};
    std::string gpu;
    std::filesystem::path scene;
    std::optional<vlx::engine::Camera> camera;
};

static std::filesystem::path getSavedPipelines()
{
    const std::filesystem::path directory = vlx::platform::getUserCacheDirectory();
    return directory.empty() ? directory : directory / "Vellumix" / "Editor" / "Pipelines";
}

static int runEditor(const Arguments& arguments, const vlx::editor::tools::LogHistory& log, Restart& restart)
{
    vlx::project::Project project;

    if(arguments.project && !vlx::project::loadProject(*arguments.project, project))
        return 1;

    vlx::engine::assets::AssetDatabase assetDatabase;

    if(arguments.project)
    {
        vlx::platform::Diagnostics::setLine("Project", project.name);
        assetDatabase.scan(project.getAssetsDirectory());
    }

    vlx::platform::WindowDesc windowDesc;
    windowDesc.title = arguments.project ? project.name + " - Vellumix" : "Vellumix";
    // If device creation takes a long time, user just see freezed window, hide
    // it

    windowDesc.hiddenOnCreation = true;
    windowDesc.focusOnShow = arguments.focus;
    windowDesc.scaleToMonitor = true;
    windowDesc.customTitleBar = true;
    windowDesc.darkFrame = true;

    auto window = vlx::platform::Window::create(windowDesc);

    if(!window)
        return 1;

    std::optional<vlx::editor::LoadingCard> loadingCard;

    if(!arguments.hidden)
    {
        loadingCard.emplace(vlx::editor::LoadingCard::Desc{
            .title = arguments.project ? project.name : "Vellumix Editor",
            .subtitle = "Vellumix " VLX_EDITOR_VERSION,
            .step = "Starting the graphics card",
            .sameMonitorAs = window->nativeHandle(),
            .focusOnShow = arguments.focus
        });
    }

    vlx::core::CpuProfiler profiler;

    vlx::engine::SettingsLayers settingsLayers = vlx::editor::openSettings(getSettingsFile(arguments), arguments.project ? project.getSettingsFile() : std::filesystem::path());

    vlx::gpu::DeviceDesc desc;
    desc.applicationName = "Vellumix Editor";
    desc.useDlss = true;
    desc.gpuName = arguments.gpu.empty() ? settingsLayers.getSettings().gpu : arguments.gpu;
    desc.savedPipelines = getSavedPipelines();
#ifdef VLX_DEBUG
    desc.useValidation = true;
#endif

    auto device = vlx::gpu::Device::create(desc);

    if(!device && !desc.gpuName.empty())
    {
        VLX_WARN("\"{}\" could not be started, choosing a graphics card automatically", desc.gpuName);
        desc.gpuName.clear();
        device = vlx::gpu::Device::create(desc);
    }

    if(!device)
        return 1;

    if(loadingCard)
        loadingCard->setProgress("Starting the editor");

    auto swapchain = vlx::gpu::Swapchain::create(*device, *window);

    if(!swapchain)
        return 1;

    auto renderGraph = vlx::graph::RenderGraph::create(*device, *swapchain);

    if(!renderGraph)
        return 1;

    vlx::core::ThreadPool threadPool;
    vlx::engine::FileStreamer streamer;

    vlx::engine::AssetStore assets;
    vlx::engine::ModelLoader models(*device, assets, assetDatabase, streamer, threadPool);

    const vlx::graph::TargetHandle viewport = renderGraph->createTarget({"Viewport", swapchain->getImageFormat(), {1280, 720}});
    auto renderer = vlx::engine::Renderer::create(*device, *renderGraph, assets, streamer, threadPool, viewport);

    if(!renderer)
        return 1;

    vlx::engine::SceneRenderer& sceneRenderer = renderer->getSceneRenderer();
    sceneRenderer.setFarWorld(&models.getFarWorld());
    vlx::engine::Pipelines& pipelines = renderer->getPipelines();
    pipelines.prepareUnusedEffects();
    pipelines.setWhenMissing(vlx::engine::WhenMissing::ShowLater);
    pipelines.setReporting(false);

    vlx::engine::script::ScriptRegistry scriptRegistry;
    vlx::engine::InputMap inputMap;
    vlx::editor::ProjectScripts projectScripts(scriptRegistry, inputMap, project, vlx::platform::getExecutableDirectory() / "sdk");
    projectScripts.build();

    vlx::engine::World world;
    auto& scene = world.createScene("Main");

    vlx::editor::PlaySession playSession(world, models, assetDatabase, streamer, scriptRegistry, inputMap, scene);

    vlx::editor::EditorCamera editorCamera;

    if(restart.camera)
        editorCamera.getCamera() = *restart.camera;

    vlx::editor::ViewportCamera viewportCamera(editorCamera);

    renderer->setScene(&scene);
    renderer->setCamera(&viewportCamera.getCamera());

    const vlx::graph::PassGroupHandle overlayPasses = renderGraph->beginGroup();
    auto selectionOutline = vlx::editor::SelectionOutline::create(*device, assets, sceneRenderer, swapchain->getImageFormat());

    if(!selectionOutline)
        return 1;

    selectionOutline->setCamera(&viewportCamera.getCamera());
    selectionOutline->addPasses(*renderGraph, viewport);

    auto entityPicker = vlx::editor::EntityPicker::create(*device, assets, sceneRenderer);

    if(!entityPicker)
        return 1;

    entityPicker->setScene(&scene);
    entityPicker->setCamera(&viewportCamera.getCamera());
    entityPicker->addPasses(*renderGraph, viewport);

    auto surfacePicker = vlx::editor::SurfacePicker::create(*device);

    if(!surfacePicker)
        return 1;

    surfacePicker->setCamera(&viewportCamera.getCamera());
    surfacePicker->addPasses(*renderGraph, sceneRenderer.getDepthTarget());

    auto viewportCapture = vlx::editor::ViewportCapture::create(*device, swapchain->getImageFormat());

    if(!viewportCapture)
        return 1;

    const vlx::graph::PassGroupHandle capturePasses = renderGraph->beginGroup();
    viewportCapture->addPasses(*renderGraph, viewport, "Viewport capture");
    renderGraph->endGroup();

    auto windowCapture = vlx::editor::WindowCapture::create(*device, swapchain->getImageFormat());

    if(!windowCapture)
        return 1;

    auto editor = vlx::editor::Editor::create(*device, *swapchain, *renderGraph, profiler, *window, assets, models, assetDatabase, streamer, threadPool, scriptRegistry, settingsLayers, getLayoutFile(arguments), getAreasFile(arguments));

    if(!editor)
        return 1;

    vlx::editor::EditorSettings startSettings = editor->getSettings();
    startSettings.gpu = desc.gpuName;
    editor->setSettings(startSettings);
    editor->setScene(&scene);
    editor->setProject(arguments.project ? &project : nullptr);
    editor->setViewport(viewport);
    editor->setCamera(&viewportCamera.getCamera());
    editor->setSceneRenderer(&sceneRenderer);
    editor->setPipelines(&pipelines);
    editor->setPlaySession(&playSession);
    editor->setScripts(&projectScripts);

    playSession.onSceneChanged = [&](vlx::engine::Scene& shown)
    {
        const bool isEditing = &shown == &scene;
        pipelines.setWhenMissing(isEditing ? vlx::engine::WhenMissing::ShowLater : editor->getSettings().shaders.whenMissing);
        pipelines.setReporting(!isEditing);

        renderer->setScene(&shown);
        entityPicker->setScene(&shown);
        editor->switchScene(&shown);
    };

    auto previewPass = std::make_unique<vlx::graph::RenderGraphPass>();
    previewPass->name = "Material preview";
    previewPass->execute = [&](vlx::gpu::CommandList& commands) { editor->renderPreviews(commands); };
    renderGraph->addPass(std::move(previewPass));

    auto uiPass = std::make_unique<vlx::graph::RenderGraphPass>();
    uiPass->name = "Editor UI";
    uiPass->color = renderGraph->getBackbuffer();
    uiPass->clear = {0.013f, 0.015f, 0.019f, 1.0f};
    uiPass->reads = {viewport};

    uiPass->execute = [&](vlx::gpu::CommandList& commands)
    {
        editor->render(commands);
    };

    windowCapture->addPasses(*renderGraph, *uiPass);
    renderGraph->addPass(std::move(uiPass));

    std::unique_ptr<vlx::editor::tools::RemoteControl> remoteControl;

    if(arguments.remote)
    {
        remoteControl = vlx::editor::tools::RemoteControl::create(*device, *editor, editorCamera, *viewportCapture, *windowCapture, *renderGraph, sceneRenderer, profiler, *window, log, threadPool, arguments.port, arguments.hidden);

        if(!remoteControl)
            VLX_WARN("Remote control is off, port {} is not available", arguments.port);
    }

    if(arguments.hidden && !remoteControl)
    {
        VLX_ERROR("A hidden editor needs remote control, nothing else could reach it");
        return 1;
    }

    models.onProgress = [&](const vlx::engine::LoadProgress& progress)
    {
        if(loadingCard && (progress.phase == vlx::engine::LoadProgress::Phase::Scene || models.hasMissingTextures()))
            loadingCard->setProgress(progress.step, progress.fraction);
    };

    auto lastFrame = std::chrono::steady_clock::now();

    vlx::platform::FrameLimiter frameLimiter;

    bool defaultScenePending = true;

    while(!editor->isQuitting())
    {
        if(window->shouldClose())
        {
            window->cancelClose();
            editor->requestQuit();
            continue;
        }

        uint32_t framebufferWidth{0}, framebufferHeight{0};
        window->framebufferSize(framebufferWidth, framebufferHeight);

        if (window->isMinimized() || framebufferWidth == 0 || framebufferHeight == 0)
        {
            window->waitEvents(0.5);

            if(remoteControl)
                remoteControl->poll();

            continue;
        }

        profiler.beginFrame();

        {
            vlx::core::CpuZone zone(profiler, "Events");

            const bool isCompiling = editor->isCompilingShaders() || !pipelines.isReady() || device->getWaitingPipelineCount() > 0;

            if(window->isFocused() || loadingCard || editor->isLoadingCells() || playSession.isWaiting() || models.isLoading() || models.isSharpening() || models.getFarWorld().isBusy() || isCompiling || editor->getLightProbeFill().isFilling() || (remoteControl && remoteControl->isBusy()))
                window->pollEvents();
            else
                window->waitEvents(0.1);
        }

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::min(std::chrono::duration<float>(now - lastFrame).count(), 0.1f);
        lastFrame = now;

        const bool isLoading = editor->isPlaying() ? playSession.isWaiting() : editor->isLoadingCells() || models.isLoading() || models.isSharpening();

        if(remoteControl && !defaultScenePending && !isLoading && !editor->isBuildingScripts() && pipelines.isReady())
        {
            vlx::core::CpuZone zone(profiler, "Remote control");
            remoteControl->poll();
        }

        const float sceneDt = remoteControl && remoteControl->isTimeFrozen() ? 0.0f : dt;

        {
            vlx::core::CpuZone zone(profiler, "Editor");
            editor->update();
        }

        {
            vlx::core::CpuZone zone(profiler, "Loading");
            models.setTextureQuality(editor->getSettings().textureQuality);
            models.setTextureStreaming(editor->getSettings().textureStreaming);
            models.update(sceneRenderer.getTextureNeeds());
        }

        {
            vlx::core::CpuZone zone(profiler, "Camera");

            const bool controlsCamera = window->getCursorMode() == vlx::platform::CursorMode::Locked || editor->isViewportHovered();

            if(controlsCamera && !editor->hasGameInput() && !editor->getGameCamera().isValid())
                editorCamera.update(window->getInput(), *window, dt);

            const vlx::gpu::Extent2D viewportExtent = renderGraph->getExtent(viewport);

            if(viewportExtent.width > 0 && viewportExtent.height > 0)
                editorCamera.getCamera().setAspect(float(viewportExtent.width) / float(viewportExtent.height));
        }

        {
            vlx::core::CpuZone zone(profiler, "Simulation");
            playSession.update(sceneDt, editor->getGameInput(), editorCamera.getCamera().getPosition());
        }

        {
            vlx::core::CpuZone zone(profiler, "Render graph");

            if(const auto picked = entityPicker->takeResult())
                editor->setSelected(*picked);

            if(const auto pick = editor->takePickRequest())
                entityPicker->requestPick(pick->x, pick->y);

            if(const auto surface = surfacePicker->takeResult())
                editor->getDecalPlacer().finish(*surface);

            if(const auto place = editor->getDecalPlacer().takeRequest())
                surfacePicker->request(*place);

            const vlx::engine::Entity gameCamera = editor->getGameCamera();

            if(editor->takeFocusRequest() && !gameCamera.isValid())
                editorCamera.frame(editor->getSelected(), assets);

            if(const auto visit = editor->takeVisit(); visit && !gameCamera.isValid())
                editorCamera.visit(visit->center, visit->radius);

            if(const auto view = editor->takeStartView())
            {
                editorCamera.cancelFocus();
                editorCamera.getCamera().setPosition(view->position);
                editorCamera.getCamera().setYaw(view->yaw);
                editorCamera.getCamera().setPitch(view->pitch);
                renderer->resetHistory();
            }

            editorCamera.animate(dt);

            renderer->setSettings(editor->getSettings());
            renderer->setDebugView(editor->getSettings().debugView);
            editor->setExposure(renderer->adaptExposure(dt));
            editorCamera.getCamera().setExposure(editor->getSettings().exposure);
            viewportCamera.update(gameCamera, editor->isPlaying());

            if(viewportCamera.hasCut())
                renderer->resetHistory();

            sceneRenderer.setLightClustering(editor->getSettings().lightClustering);
            sceneRenderer.setSceneLoading(models.isLoading());
            sceneRenderer.setShadersLoading(editor->isCompilingShaders());
            renderer->holdPicture(playSession.isWaiting());
            renderer->update(sceneDt);

            selectionOutline->setEntity(editor->getSelected());

            const bool isViewportNeeded = editor->isViewportVisible() || editor->getLightProbeFill().isFilling() || (remoteControl && remoteControl->isBusy());
            renderer->setEnabled(isViewportNeeded);
            renderGraph->setEnabled(overlayPasses, isViewportNeeded && !renderer->isPicturePaused());
            renderGraph->setEnabled(capturePasses, isViewportNeeded);
            windowCapture->update(*renderGraph);
            renderGraph->execute(&profiler);

            if(renderer->getUpscalingMethod() != editor->getSettings().upscalingMethod)
            {
                vlx::editor::EditorSettings settings = editor->getSettings();
                settings.upscalingMethod = renderer->getUpscalingMethod();
                editor->setSettings(settings);
            }
        }

        {
            vlx::core::CpuZone zone(profiler, "Frame cap");
            frameLimiter.setMaxFps(static_cast<float>(editor->getSettings().maxFps));
            frameLimiter.wait();
        }

        profiler.endFrame();

        if(defaultScenePending)
        {
            defaultScenePending = false;

            if(restart.scene.empty())
                editor->openDefaultScene();
            else
                editor->openScene(restart.scene);

            models.finishModels();
        }
        else if(loadingCard && !models.hasMissingTextures())
        {
            window->show();
            loadingCard.reset();
        }
    }

    device->waitIdle();

    restart.wanted = editor->isRestarting();
    restart.gpu = editor->getSettings().gpu;
    restart.scene = editor->getScenePath();
    restart.camera = editorCamera.getCamera();

    return 0;
}

int main(int argc, char** argv)
{
    const vlx::editor::tools::LogHistory log;
    Arguments arguments = parseArguments(vlx::platform::getArguments(argc, argv));
    Restart restart;

    const auto diagnostics = vlx::platform::Diagnostics::start({
        .program = "Vellumix Editor",
        .version = VLX_EDITOR_VERSION,
        .directory = getLogDirectory(arguments)
    });

    while(true)
    {
        if(const int result = runEditor(arguments, log, restart); result != 0)
            return result;

        if(!restart.wanted)
            return 0;

        VLX_INFO("Starting the editor again");
        arguments.gpu = restart.gpu;
    }
}
