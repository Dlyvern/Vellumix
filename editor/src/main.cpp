#include "vellumix/core/log.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/platform/frame_limiter.hpp"
#include "vellumix/platform/window.hpp"

#include <algorithm>
#include <chrono>

#include "engine/asset_store.hpp"
#include "engine/scene_renderer.hpp"
#include "engine/world.hpp"

#include "vellumix/math/math.hpp"

#include "editor.hpp"
#include "editor_camera.hpp"
#include "test_scene.hpp"

int main(int argc, char** argv)
{
    vlx::platform::WindowDesc windowDesc;
    // If device creation takes a long time, user just see freezed window, hide
    // it

    windowDesc.hiddenOnCreation = true;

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

    if(argc < 2)
        VLX_WARN("No image given, usage: vellumix_editor <path to image>");

    vlx::engine::AssetStore assets;

    auto sceneRenderer = vlx::engine::SceneRenderer::create(assets, swapchain->getImageFormat(), vlx::graph::RenderGraph::k_depthFormat);

    if(!sceneRenderer)
        return 1;

    vlx::engine::World world;
    auto& scene = world.createScene("Test");

    const vlx::editor::TestScene testScene = vlx::editor::createTestScene(*device, assets, scene, argc > 1 ? argv[1] : "");
    vlx::engine::Entity cube = testScene.spinningCube;

    const auto startTime = std::chrono::steady_clock::now();

    vlx::editor::EditorCamera editorCamera;

    sceneRenderer->setScene(&scene);
    sceneRenderer->setCamera(&editorCamera.getCamera());
    const vlx::graph::TargetHandle viewport = renderGraph->createTarget({"Viewport", swapchain->getImageFormat(), {1280, 720}});

    sceneRenderer->addPasses(*renderGraph, viewport);

    auto editor = vlx::editor::Editor::create(*device, *swapchain, *renderGraph, profiler, *window, assets);

    if(!editor)
        return 1;

    editor->setScene(&scene);
    editor->setViewport(viewport);

    auto uiPass = std::make_unique<vlx::graph::RenderGraphPass>();
    uiPass->name = "Editor UI";
    uiPass->color = renderGraph->getBackbuffer();
    uiPass->clear = {0.09f, 0.098f, 0.11f, 1.0f};
    uiPass->reads = {viewport};
    uiPass->execute = [&](vlx::gpu::CommandList& commands)
    {
        editor->render(commands);
    };

    renderGraph->addPass(std::move(uiPass));

    window->show();

    auto lastFrame = std::chrono::steady_clock::now();

    vlx::platform::FrameLimiter frameLimiter;

    while(!window->shouldClose())
    {
        uint32_t framebufferWidth{0}, framebufferHeight{0};
        window->framebufferSize(framebufferWidth, framebufferHeight);

        if (window->isMinimized() || framebufferWidth == 0 || framebufferHeight == 0)
        {
            window->waitEvents(0.5);
            continue;
        }

        profiler.beginFrame();

        {
            vlx::core::CpuZone zone(profiler, "Events");

            if (window->isFocused())
                window->pollEvents();
            else
                window->waitEvents(0.1);
        }

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::min(std::chrono::duration<float>(now - lastFrame).count(), 0.1f);
        lastFrame = now;

        {
            vlx::core::CpuZone zone(profiler, "Editor");
            editor->update(dt);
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
            vlx::core::CpuZone zone(profiler, "Update");

            const float time = std::chrono::duration<float>(now - startTime).count();
            cube.transform().rotation = vlx::math::angleAxis(time, {0.0f, 1.0f, 0.0f});
        }

        {
            vlx::core::CpuZone zone(profiler, "Render graph");
            renderGraph->execute(&profiler);
        }

        {
            vlx::core::CpuZone zone(profiler, "Frame cap");
            frameLimiter.setMaxFps(static_cast<float>(editor->getSettings().maxFps));
            frameLimiter.wait();
        }

        profiler.endFrame();
    }

    device->waitIdle();
}
