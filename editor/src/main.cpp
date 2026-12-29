#include "vellumix/core/log.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/platform/diagnostics.hpp"
#include "vellumix/platform/frame_limiter.hpp"
#include "vellumix/platform/user_directory.hpp"
#include "vellumix/platform/window.hpp"

#include <algorithm>
#include <chrono>

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/auto_exposure.hpp"
#include "engine/bloom.hpp"
#include "engine/input/input_map.hpp"
#include "engine/model_loader.hpp"
#include "engine/motion_vectors.hpp"
#include "engine/scene_renderer.hpp"
#include "engine/sky_renderer.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/temporal_anti_aliasing.hpp"
#include "engine/tonemapper.hpp"
#include "engine/upscaler.hpp"
#include "engine/world.hpp"

#include "vellumix/math/math.hpp"

#include "editor.hpp"
#include "editor_camera.hpp"
#include "entity_picker.hpp"
#include "loading_card.hpp"
#include "mover.hpp"
#include "play_session.hpp"
#include "selection_outline.hpp"
#include "settings_files.hpp"
#include "spinner.hpp"
#include "tools/remote_control.hpp"
#include "viewport_camera.hpp"
#include "viewport_capture.hpp"

#include "vellumix/project/project.hpp"
#include "vellumix/remote/protocol.hpp"

#include <charconv>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace
{
    constexpr uint32_t k_maxWorkerThreads = 8;

    uint32_t chooseWorkerCount()
    {
        const uint32_t cores = std::thread::hardware_concurrency();
        return std::clamp(cores, 2u, k_maxWorkerThreads + 1) - 1;
    }

    struct Arguments
    {
        std::optional<std::filesystem::path> project;
        uint16_t port{vlx::remote::k_defaultPort};
        bool remote{true};
        bool focus{true};
        bool hidden{false};
        std::string gpu;
    };

    Arguments parseArguments(int argc, char** argv)
    {
        Arguments arguments;

        for(int i = 1; i < argc; ++i)
        {
            const std::string_view argument = argv[i];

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
                arguments.gpu = i + 1 < argc ? argv[++i] : "";
            }
            else if(argument == "--port")
            {
                const std::string_view text = i + 1 < argc ? argv[++i] : "";
                uint16_t port = 0;
                const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), port);

                if(error == std::errc{} && end == text.data() + text.size() && port != 0)
                    arguments.port = port;
                else
                    VLX_WARN("Invalid port \"{}\", using {}", text, arguments.port);
            }
            else if(argument == "--project")
            {
                arguments.project = i + 1 < argc ? argv[++i] : "";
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

static int runEditor(const Arguments& arguments, Restart& restart)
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

    vlx::core::ThreadPool threadPool(chooseWorkerCount());
    vlx::engine::FileStreamer streamer;

    vlx::engine::AssetStore assets;
    vlx::engine::ModelLoader models(*device, assets, assetDatabase, threadPool);

    auto sceneRenderer = vlx::engine::SceneRenderer::create(*device, assets, streamer, threadPool, vlx::gpu::Format::RGBA16Sfloat, vlx::graph::RenderGraph::k_depthFormat);

    if(!sceneRenderer)
        return 1;

    auto skyRenderer = vlx::engine::SkyRenderer::create(vlx::gpu::Format::RGBA16Sfloat);

    if(!skyRenderer)
        return 1;

    auto autoExposure = vlx::engine::AutoExposure::create(*device);

    if(!autoExposure)
        return 1;

    auto bloom = vlx::engine::Bloom::create(vlx::gpu::Format::RGBA16Sfloat);

    if(!bloom)
        return 1;

    auto tonemapper = vlx::engine::Tonemapper::create(swapchain->getImageFormat());

    if(!tonemapper)
        return 1;

    auto motionVectors = vlx::engine::MotionVectors::create(swapchain->getImageFormat());

    if(!motionVectors)
        return 1;

    auto temporalAntiAliasing = vlx::engine::TemporalAntiAliasing::create(vlx::gpu::Format::RGBA16Sfloat);

    if(!temporalAntiAliasing)
        return 1;

    auto upscaler = vlx::engine::Upscaler::create(*device);

    if(!upscaler)
        return 1;

    vlx::engine::World world;
    auto& scene = world.createScene("Main");

    vlx::engine::script::ScriptRegistry scriptRegistry;
    scriptRegistry.add<vlx::editor::Spinner>("Spinner");
    scriptRegistry.add<vlx::editor::Mover>("Mover");

    using vlx::platform::Key;
    vlx::engine::InputMap inputMap;

    vlx::engine::Axis2DAction move = inputMap.addAxis2D("Move");
    move.bind(vlx::engine::Keys2D{.up = Key::W, .down = Key::S, .left = Key::A, .right = Key::D});
    move.bind(vlx::engine::Stick::Left).deadzone(0.15f);

    vlx::engine::Axis2DAction look = inputMap.addAxis2D("Look");
    look.bind(vlx::engine::MouseDelta{}).scale(0.1f);
    look.bind(vlx::engine::Stick::Right).deadzone(0.15f).scale(150.0f).perSecond();

    vlx::engine::ButtonAction jump = inputMap.addButton("Jump");
    jump.bind(Key::Space);
    jump.bind(vlx::platform::GamepadButton::A);

    vlx::editor::PlaySession playSession(world, models, scriptRegistry, inputMap, scene);

    vlx::editor::EditorCamera editorCamera;

    if(restart.camera)
        editorCamera.getCamera() = *restart.camera;

    vlx::editor::ViewportCamera viewportCamera(editorCamera);

    sceneRenderer->setScene(&scene);
    sceneRenderer->setCamera(&viewportCamera.getCamera());
    sceneRenderer->setSky(skyRenderer.get());
    skyRenderer->setScene(&scene);
    skyRenderer->setCamera(&viewportCamera.getCamera());
    autoExposure->setCamera(&viewportCamera.getCamera());
    motionVectors->setCamera(&viewportCamera.getCamera());
    temporalAntiAliasing->setCamera(&viewportCamera.getCamera());
    upscaler->setCamera(&viewportCamera.getCamera());
    const vlx::graph::TargetHandle viewport = renderGraph->createTarget({"Viewport", swapchain->getImageFormat(), {1280, 720}});

    const vlx::graph::TargetHandle sceneColor = renderGraph->createTarget({"Scene color", vlx::gpu::Format::RGBA16Sfloat, renderGraph->getExtent(viewport)});

    const vlx::graph::PassGroupHandle lightingPasses = renderGraph->beginGroup();
    skyRenderer->addLightingPasses(*renderGraph);
    sceneRenderer->addLightingPasses(*renderGraph, sceneColor);

    const vlx::graph::PassGroupHandle picturePasses = renderGraph->beginGroup();
    sceneRenderer->addPasses(*renderGraph);
    skyRenderer->addSkyPasses(*renderGraph, sceneColor, sceneRenderer->getDepthTarget());
    motionVectors->addPasses(*renderGraph, sceneRenderer->getDepthTarget());
    sceneRenderer->addObjectMotionPass(*renderGraph, motionVectors->getMotionTarget());
    sceneRenderer->addScreenRayPasses(*renderGraph, motionVectors->getMotionTarget());
    sceneRenderer->addFogPass(*renderGraph);
    temporalAntiAliasing->addPasses(*renderGraph, sceneColor, sceneRenderer->getDepthTarget(), motionVectors->getMotionTarget());
    autoExposure->addPasses(*renderGraph, sceneColor);
    upscaler->addPasses(*renderGraph, sceneColor, sceneRenderer->getDepthTarget(), motionVectors->getMotionTarget(), viewport);
    bloom->addPasses(*renderGraph, sceneColor);
    tonemapper->addPasses(*renderGraph, sceneColor, viewport);
    motionVectors->addViewPass(*renderGraph, viewport);

    auto selectionOutline = vlx::editor::SelectionOutline::create(assets, *sceneRenderer, swapchain->getImageFormat());

    if(!selectionOutline)
        return 1;

    selectionOutline->setCamera(&viewportCamera.getCamera());
    selectionOutline->addPasses(*renderGraph, viewport);

    auto entityPicker = vlx::editor::EntityPicker::create(*device, assets, *sceneRenderer);

    if(!entityPicker)
        return 1;

    entityPicker->setScene(&scene);
    entityPicker->setCamera(&viewportCamera.getCamera());
    entityPicker->addPasses(*renderGraph, viewport);

    auto viewportCapture = vlx::editor::ViewportCapture::create(*device, swapchain->getImageFormat());

    if(!viewportCapture)
        return 1;

    const vlx::graph::PassGroupHandle capturePasses = renderGraph->beginGroup();
    viewportCapture->addPasses(*renderGraph, viewport);
    renderGraph->endGroup();

    auto editor = vlx::editor::Editor::create(*device, *swapchain, *renderGraph, profiler, *window, assets, models, assetDatabase, threadPool, scriptRegistry, settingsLayers, getLayoutFile(arguments));

    if(!editor)
        return 1;

    vlx::editor::EditorSettings startSettings = editor->getSettings();
    startSettings.gpu = desc.gpuName;
    editor->setSettings(startSettings);
    editor->setScene(&scene);
    editor->setProject(arguments.project ? &project : nullptr);
    editor->setViewport(viewport);
    editor->setCamera(&viewportCamera.getCamera());
    editor->setSceneRenderer(sceneRenderer.get());
    editor->setPlaySession(&playSession);

    playSession.onSceneChanged = [&](vlx::engine::Scene& shown)
    {
        sceneRenderer->setScene(&shown);
        skyRenderer->setScene(&shown);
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

    renderGraph->addPass(std::move(uiPass));

    std::unique_ptr<vlx::editor::tools::RemoteControl> remoteControl;

    if(arguments.remote)
    {
        remoteControl = vlx::editor::tools::RemoteControl::create(*device, *editor, editorCamera, *viewportCapture, *renderGraph, *sceneRenderer, profiler, *window, threadPool, arguments.port);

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
    bool isPicturePaused = false;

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

            if(window->isFocused() || loadingCard || models.isLoading() || editor->getLightProbeFill().isFilling() || (remoteControl && remoteControl->isBusy()))
                window->pollEvents();
            else
                window->waitEvents(0.1);
        }

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::min(std::chrono::duration<float>(now - lastFrame).count(), 0.1f);
        lastFrame = now;

        if(remoteControl && !defaultScenePending && !models.isLoading())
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
            models.update();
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

            if(sceneDt > 0.0f)
                playSession.update(sceneDt, editor->getGameInput());
        }

        {
            vlx::core::CpuZone zone(profiler, "Render graph");

            if(const auto picked = entityPicker->takeResult())
                editor->setSelected(*picked);

            if(const auto pick = editor->takePickRequest())
                entityPicker->requestPick(pick->x, pick->y);

            const vlx::engine::Entity gameCamera = editor->getGameCamera();

            if(editor->takeFocusRequest() && !gameCamera.isValid())
                editorCamera.frame(editor->getSelected(), assets);

            editorCamera.animate(dt);
            autoExposure->setSettings(editor->getSettings().autoExposure);
            autoExposure->setMeasuring(editor->getSettings().debugView == vlx::engine::DebugView::Lit);
            editor->setExposure(autoExposure->adapt(editor->getSettings().exposure, dt));
            editorCamera.getCamera().setExposure(editor->getSettings().exposure);
            viewportCamera.update(gameCamera, editor->isPlaying());

            const bool wasPicturePaused = std::exchange(isPicturePaused, sceneRenderer->isPicturePaused());

            if(viewportCamera.hasCut() || (wasPicturePaused && !isPicturePaused))
            {
                autoExposure->resetHistory();
                temporalAntiAliasing->resetHistory();
                upscaler->resetHistory();
                sceneRenderer->resetHistory();
                skyRenderer->resetHistory();
            }

            tonemapper->setCurve(editor->getSettings().tonemapCurve);
            const bool showsLighting = vlx::engine::showsLighting(editor->getSettings().debugView);
            upscaler->setMode(showsLighting ? editor->getSettings().upscaling : vlx::engine::Upscaling::Off);
            upscaler->setMethod(editor->getSettings().upscalingMethod);
            upscaler->setPictureScale(showsLighting ? static_cast<float>(editor->getSettings().renderScale) / 100.0f : 1.0f);
            renderGraph->resizeTarget(sceneColor, upscaler->getRenderExtent(renderGraph->getExtent(viewport)));
            bloom->setColor(upscaler->getResult());
            tonemapper->setInput(upscaler->getResult());

            const bool upscales = upscaler->getMode() != vlx::engine::Upscaling::Off;
            const vlx::engine::AntiAliasing antiAliasing = showsLighting && !upscales ? editor->getSettings().antiAliasing : vlx::engine::AntiAliasing::Off;
            tonemapper->setFxaa(antiAliasing == vlx::engine::AntiAliasing::Fxaa);
            temporalAntiAliasing->setEnabled(antiAliasing == vlx::engine::AntiAliasing::Taa);
            sceneRenderer->setDebugView(editor->getSettings().debugView);
            sceneRenderer->setReflectionSettings(editor->getSettings().reflections);
            sceneRenderer->setBouncedLightSettings(editor->getSettings().bouncedLight);
            motionVectors->setEnabled(upscales || temporalAntiAliasing->isEnabled() || sceneRenderer->usesReflections() || sceneRenderer->usesBouncedLight());
            temporalAntiAliasing->setSharpness(editor->getSettings().sharpness);
            upscaler->setSharpness(editor->getSettings().sharpness);
            sceneRenderer->setJitter(upscales ? upscaler->getJitter() : temporalAntiAliasing->getJitter());
            sceneRenderer->setTextureBias(upscales ? upscaler->getTextureBias() : temporalAntiAliasing->getTextureBias());
            sceneRenderer->setAmbientIlluminance(vlx::math::Vec3(editor->getSettings().ambient));
            sceneRenderer->setEmissiveStrength(editor->getSettings().emissiveStrength);
            sceneRenderer->setLightClustering(editor->getSettings().lightClustering);
            sceneRenderer->setModelDetail(editor->getSettings().modelDetail);
            sceneRenderer->setShadowSettings(editor->getSettings().shadows);
            sceneRenderer->setContactShadowSettings(editor->getSettings().contactShadows);
            sceneRenderer->setProbeSettings(editor->getSettings().probes);
            sceneRenderer->setSceneLoading(models.isLoading());
            sceneRenderer->setAmbientOcclusionSettings(editor->getSettings().ambientOcclusion);
            sceneRenderer->setFogSettings(editor->getSettings().fog);
            skyRenderer->setSettings(editor->getSettings().sky);
            skyRenderer->setVisible(showsLighting);
            sceneRenderer->advance(sceneDt);
            skyRenderer->advance(sceneDt);
            bloom->setSettings(editor->getSettings().bloom);
            bloom->setVisible(editor->getSettings().debugView == vlx::engine::DebugView::Lit);
            motionVectors->setVisible(editor->getSettings().debugView == vlx::engine::DebugView::Motion);
            sceneRenderer->setObjectMotion(motionVectors->isEnabled() || motionVectors->isVisible());

            selectionOutline->setEntity(editor->getSelected());

            const bool isViewportNeeded = editor->isViewportVisible() || editor->getLightProbeFill().isFilling() || (remoteControl && remoteControl->isBusy());
            renderGraph->setEnabled(lightingPasses, isViewportNeeded);
            renderGraph->setEnabled(picturePasses, isViewportNeeded && !isPicturePaused);
            renderGraph->setEnabled(capturePasses, isViewportNeeded);
            renderGraph->execute(&profiler);

            if(upscaler->getMethod() != editor->getSettings().upscalingMethod)
            {
                vlx::editor::EditorSettings settings = editor->getSettings();
                settings.upscalingMethod = upscaler->getMethod();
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
    Arguments arguments = parseArguments(argc, argv);
    Restart restart;

    const auto diagnostics = vlx::platform::Diagnostics::start({
        .program = "Vellumix Editor",
        .version = VLX_EDITOR_VERSION,
        .directory = getLogDirectory(arguments)
    });

    while(true)
    {
        if(const int result = runEditor(arguments, restart); result != 0)
            return result;

        if(!restart.wanted)
            return 0;

        VLX_INFO("Starting the editor again");
        arguments.gpu = restart.gpu;
    }
}
