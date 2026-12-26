#include "vellumix/core/log.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/platform/frame_limiter.hpp"
#include "vellumix/platform/user_directory.hpp"
#include "vellumix/platform/window.hpp"

#include <algorithm>
#include <chrono>

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/auto_exposure.hpp"
#include "engine/bloom.hpp"
#include "engine/model_loader.hpp"
#include "engine/motion_vectors.hpp"
#include "engine/scene_renderer.hpp"
#include "engine/sky_renderer.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/script/script_runner.hpp"
#include "engine/temporal_anti_aliasing.hpp"
#include "engine/tonemapper.hpp"
#include "engine/world.hpp"

#include "vellumix/math/math.hpp"

#include "editor.hpp"
#include "editor_camera.hpp"
#include "entity_picker.hpp"
#include "selection_outline.hpp"
#include "tools/remote_control.hpp"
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
} //namespace

int main(int argc, char** argv)
{
    const Arguments arguments = parseArguments(argc, argv);

    vlx::project::Project project;

    if(arguments.project && !vlx::project::loadProject(*arguments.project, project))
        return 1;

    vlx::engine::assets::AssetDatabase assetDatabase;

    if(arguments.project)
        assetDatabase.scan(project.getAssetsDirectory());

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

    vlx::core::CpuProfiler profiler;

    vlx::gpu::DeviceDesc desc;
    desc.applicationName = "Vellumix Editor";
#ifdef VLX_DEBUG
    desc.useValidation = true;
#endif

    auto device = vlx::gpu::Device::create(desc);

    if(!device)
        return 1;

    auto swapchain = vlx::gpu::Swapchain::create(*device, *window);

    if(!swapchain)
        return 1;

    auto renderGraph = vlx::graph::RenderGraph::create(*device, *swapchain);

    if(!renderGraph)
        return 1;

    vlx::core::ThreadPool threadPool(chooseWorkerCount());

    vlx::engine::AssetStore assets;
    vlx::engine::ModelLoader models(*device, assets, assetDatabase, threadPool);

    auto sceneRenderer = vlx::engine::SceneRenderer::create(*device, assets, vlx::gpu::Format::RGBA16Sfloat, vlx::graph::RenderGraph::k_depthFormat);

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

    vlx::engine::World world;
    auto& scene = world.createScene("Main");

    vlx::engine::script::ScriptRegistry scriptRegistry;
    vlx::engine::script::ScriptRunner scriptRunner;

    vlx::editor::EditorCamera editorCamera;

    sceneRenderer->setScene(&scene);
    sceneRenderer->setCamera(&editorCamera.getCamera());
    sceneRenderer->setSky(skyRenderer.get());
    skyRenderer->setScene(&scene);
    skyRenderer->setCamera(&editorCamera.getCamera());
    autoExposure->setCamera(&editorCamera.getCamera());
    motionVectors->setCamera(&editorCamera.getCamera());
    temporalAntiAliasing->setCamera(&editorCamera.getCamera());
    const vlx::graph::TargetHandle viewport = renderGraph->createTarget({"Viewport", swapchain->getImageFormat(), {1280, 720}});

    const vlx::graph::TargetHandle sceneColor = renderGraph->createTarget({"Scene color", vlx::gpu::Format::RGBA16Sfloat, {}, viewport});

    skyRenderer->addLightingPasses(*renderGraph);
    sceneRenderer->addPasses(*renderGraph, sceneColor);
    skyRenderer->addSkyPasses(*renderGraph, sceneColor, sceneRenderer->getDepthTarget());
    motionVectors->addPasses(*renderGraph, sceneRenderer->getDepthTarget());
    sceneRenderer->addObjectMotionPass(*renderGraph, motionVectors->getMotionTarget());
    temporalAntiAliasing->addPasses(*renderGraph, sceneColor, sceneRenderer->getDepthTarget(), motionVectors->getMotionTarget());
    autoExposure->addPasses(*renderGraph, sceneColor);
    bloom->addPasses(*renderGraph, sceneColor);
    tonemapper->addPasses(*renderGraph, sceneColor, viewport);
    motionVectors->addViewPass(*renderGraph, viewport);

    auto selectionOutline = vlx::editor::SelectionOutline::create(assets, swapchain->getImageFormat());

    if(!selectionOutline)
        return 1;

    selectionOutline->setCamera(&editorCamera.getCamera());
    selectionOutline->addPasses(*renderGraph, viewport);

    auto entityPicker = vlx::editor::EntityPicker::create(*device, assets);

    if(!entityPicker)
        return 1;

    entityPicker->setScene(&scene);
    entityPicker->setCamera(&editorCamera.getCamera());
    entityPicker->addPasses(*renderGraph, viewport);

    auto viewportCapture = vlx::editor::ViewportCapture::create(*device, swapchain->getImageFormat());

    if(!viewportCapture)
        return 1;

    viewportCapture->addPasses(*renderGraph, viewport);

    auto editor = vlx::editor::Editor::create(*device, *swapchain, *renderGraph, profiler, *window, assets, models, assetDatabase, getLayoutFile(arguments));

    if(!editor)
        return 1;

    editor->setScene(&scene);
    editor->setProject(arguments.project ? &project : nullptr);
    editor->setViewport(viewport);
    editor->setCamera(&editorCamera.getCamera());
    editor->setSceneRenderer(sceneRenderer.get());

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

    if(!arguments.hidden)
        window->show();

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

            if(window->isFocused() || (remoteControl && remoteControl->isBusy()))
                window->pollEvents();
            else
                window->waitEvents(0.1);
        }

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::min(std::chrono::duration<float>(now - lastFrame).count(), 0.1f);
        lastFrame = now;

        if(remoteControl)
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
            vlx::core::CpuZone zone(profiler, "Camera");

            if(window->getCursorMode() == vlx::platform::CursorMode::Locked || editor->isViewportHovered())
                editorCamera.update(window->getInput(), *window, dt);

            const vlx::gpu::Extent2D viewportExtent = renderGraph->getExtent(viewport);

            if(viewportExtent.width > 0 && viewportExtent.height > 0)
                editorCamera.getCamera().setAspect(float(viewportExtent.width) / float(viewportExtent.height));
        }

        {
            vlx::core::CpuZone zone(profiler, "Scripts");
            scriptRunner.update(sceneDt);
        }

        {
            vlx::core::CpuZone zone(profiler, "Render graph");

            if(const auto picked = entityPicker->takeResult())
                editor->setSelected(*picked);

            if(const auto pick = editor->takePickRequest())
                entityPicker->requestPick(pick->x, pick->y);

            if(editor->takeFocusRequest())
                editorCamera.frame(editor->getSelected(), assets);

            editorCamera.animate(dt);
            autoExposure->setSettings(editor->getSettings().autoExposure);
            autoExposure->setMeasuring(editor->getSettings().debugView == vlx::engine::DebugView::Lit);
            editor->setExposure(autoExposure->adapt(editor->getSettings().exposure, dt));
            editorCamera.getCamera().setExposure(editor->getSettings().exposure);
            tonemapper->setCurve(editor->getSettings().tonemapCurve);
            const vlx::engine::AntiAliasing antiAliasing = vlx::engine::showsLighting(editor->getSettings().debugView) ? editor->getSettings().antiAliasing : vlx::engine::AntiAliasing::Off;
            tonemapper->setFxaa(antiAliasing == vlx::engine::AntiAliasing::Fxaa);
            temporalAntiAliasing->setEnabled(antiAliasing == vlx::engine::AntiAliasing::Taa);
            motionVectors->setEnabled(antiAliasing == vlx::engine::AntiAliasing::Taa);
            temporalAntiAliasing->setSharpness(editor->getSettings().sharpness);
            sceneRenderer->setJitter(temporalAntiAliasing->getJitter());
            sceneRenderer->setTextureBias(temporalAntiAliasing->getTextureBias());
            sceneRenderer->setDebugView(editor->getSettings().debugView);
            sceneRenderer->setAmbientIlluminance(vlx::math::Vec3(editor->getSettings().ambient));
            sceneRenderer->setEmissiveStrength(editor->getSettings().emissiveStrength);
            sceneRenderer->setLightClustering(editor->getSettings().lightClustering);
            sceneRenderer->setShadowSettings(editor->getSettings().shadows);
            sceneRenderer->setProbeSettings(editor->getSettings().probes);
            sceneRenderer->setAmbientOcclusionSettings(editor->getSettings().ambientOcclusion);
            skyRenderer->setSettings(editor->getSettings().sky);
            skyRenderer->setVisible(vlx::engine::showsLighting(editor->getSettings().debugView));
            skyRenderer->advance(sceneDt);
            bloom->setSettings(editor->getSettings().bloom);
            bloom->setVisible(editor->getSettings().debugView == vlx::engine::DebugView::Lit);
            motionVectors->setVisible(editor->getSettings().debugView == vlx::engine::DebugView::Motion);
            sceneRenderer->setObjectMotion(motionVectors->isEnabled() || motionVectors->isVisible());

            selectionOutline->setEntity(editor->getSelected());
            renderGraph->execute(&profiler);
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
            editor->openDefaultScene();
        }
    }

    device->waitIdle();
}
