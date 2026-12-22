#include "vellumix/core/log.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/platform/frame_limiter.hpp"
#include "vellumix/platform/window.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "engine/world.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/math/math.hpp"

#include "stb_image.h"

#include "editor.hpp"
#include "editor_camera.hpp"
#include "spirv.hpp"

struct Vertex
{
    float position[3];
    float uv[2];
};

struct PushConstants
{
    vlx::math::Mat4 mvp;
    uint32_t textureIndex;
};

const Vertex vertices[] =
{
    {{-0.5f, -0.5f,  0.5f}, {0.0f, 1.0f}},
    {{ 0.5f, -0.5f,  0.5f}, {1.0f, 1.0f}},
    {{ 0.5f,  0.5f,  0.5f}, {1.0f, 0.0f}},
    {{-0.5f,  0.5f,  0.5f}, {0.0f, 0.0f}},

    {{ 0.5f, -0.5f, -0.5f}, {0.0f, 1.0f}},
    {{-0.5f, -0.5f, -0.5f}, {1.0f, 1.0f}},
    {{-0.5f,  0.5f, -0.5f}, {1.0f, 0.0f}},
    {{ 0.5f,  0.5f, -0.5f}, {0.0f, 0.0f}},

    {{-0.5f, -0.5f, -0.5f}, {0.0f, 1.0f}},
    {{-0.5f, -0.5f,  0.5f}, {1.0f, 1.0f}},
    {{-0.5f,  0.5f,  0.5f}, {1.0f, 0.0f}},
    {{-0.5f,  0.5f, -0.5f}, {0.0f, 0.0f}},

    {{ 0.5f, -0.5f,  0.5f}, {0.0f, 1.0f}},
    {{ 0.5f, -0.5f, -0.5f}, {1.0f, 1.0f}},
    {{ 0.5f,  0.5f, -0.5f}, {1.0f, 0.0f}},
    {{ 0.5f,  0.5f,  0.5f}, {0.0f, 0.0f}},

    {{-0.5f,  0.5f,  0.5f}, {0.0f, 1.0f}},
    {{ 0.5f,  0.5f,  0.5f}, {1.0f, 1.0f}},
    {{ 0.5f,  0.5f, -0.5f}, {1.0f, 0.0f}},
    {{-0.5f,  0.5f, -0.5f}, {0.0f, 0.0f}},

    {{-0.5f, -0.5f, -0.5f}, {0.0f, 1.0f}},
    {{ 0.5f, -0.5f, -0.5f}, {1.0f, 1.0f}},
    {{ 0.5f, -0.5f,  0.5f}, {1.0f, 0.0f}},
    {{-0.5f, -0.5f,  0.5f}, {0.0f, 0.0f}},
};

const uint32_t indices[] =
{
     0,  1,  2,  2,  3,  0,
     4,  5,  6,  6,  7,  4,
     8,  9, 10, 10, 11,  8,
    12, 13, 14, 14, 15, 12,
    16, 17, 18, 18, 19, 16,
    20, 21, 22, 22, 23, 20,
};

namespace
{
    std::unique_ptr<vlx::gpu::Texture> loadTexture(vlx::gpu::Device& device, const std::filesystem::path& path)
    {
        int width = 0;
        int height = 0;
        int channels = 0;

        stbi_uc* pixels = stbi_load(path.string().c_str(), &width, &height, &channels, 4);

        if(!pixels)
        {
            VLX_ERROR("Failed to load image {}: {}", path.string(), stbi_failure_reason());
            return nullptr;
        }

        vlx::gpu::TextureDesc desc;
        desc.format = vlx::gpu::Format::RGBA8Srgb;
        desc.extent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
        desc.usage = vlx::gpu::TextureUsage::Sampled;
        desc.data = pixels;

        auto texture = vlx::gpu::Texture::create(device, desc);

        stbi_image_free(pixels);

        return texture;
    }
} // namespace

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

    auto pass = std::make_unique<vlx::graph::RenderGraphPass>();
    pass->clear = {0.1f, 0.1f, 0.12f, 1.0f};
    pass->name = "Cube";

    vlx::gpu::BufferDesc bufferDesc;
    bufferDesc.usage = vlx::gpu::BufferUsage::Vertex;
    bufferDesc.data = vertices;
    bufferDesc.size = sizeof(vertices);

    auto vertexBuffer = vlx::gpu::Buffer::create(*device, bufferDesc);

    if(!vertexBuffer)
        return 1;

    vlx::gpu::BufferDesc indexDesc;
    indexDesc.usage = vlx::gpu::BufferUsage::Index;
    indexDesc.data = indices;
    indexDesc.size = sizeof(indices);

    auto indexBuffer = vlx::gpu::Buffer::create(*device, indexDesc);

    if(!indexBuffer)
        return 1;

    vlx::gpu::GraphicsPipelineDesc pipelineDesc;
    pipelineDesc.vertexShader =
        vlx::editor::loadSpirv(VLX_SHADER_DIR "/static_mesh.vert.spv");
    pipelineDesc.fragmentShader =
        vlx::editor::loadSpirv(VLX_SHADER_DIR "/static_mesh.frag.spv");
    pipelineDesc.colorFormat = swapchain->getImageFormat();
    pipelineDesc.cullMode = vlx::gpu::CullMode::Back;
    pipelineDesc.depthFormat = vlx::graph::RenderGraph::k_depthFormat;

    pipelineDesc.vertexStride = sizeof(Vertex);
    pipelineDesc.vertexAttributes =
        {
            {0, vlx::gpu::VertexFormat::Float3, offsetof(Vertex, position)},
            {1, vlx::gpu::VertexFormat::Float2, offsetof(Vertex, uv)},
    };

    if(pipelineDesc.vertexShader.empty() ||
        pipelineDesc.fragmentShader.empty())
        return 1;

    std::unique_ptr<vlx::gpu::Texture> texture;

    if(argc > 1)
        texture = loadTexture(*device, argv[1]);
    else
        VLX_WARN("No image given, usage: vellumix_editor <path to image>");

    const uint32_t textureIndex = texture ? texture->getIndex() : 0;

    const auto startTime = std::chrono::steady_clock::now();

    vlx::editor::EditorCamera editorCamera;

    vlx::engine::World world;
    auto& scene = world.createScene("Test");

    auto cube = scene.createEntity();

    auto cube2 = scene.createEntity();
    cube2.transform().position = {1.5f, 0.0f, -1.0f};
    cube2.transform().scale = vlx::math::Vec3(0.5f);

    const vlx::engine::components::StaticMesh cubeMesh{vertexBuffer.get(), indexBuffer.get(), static_cast<uint32_t>(std::size(indices))};

    cube.add<vlx::engine::components::StaticMesh>(cubeMesh);
    cube2.add<vlx::engine::components::StaticMesh>(cubeMesh);

    pass->execute = [&](vlx::gpu::CommandList& commands)
    {
        const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count();

        const auto extent = swapchain->getExtent();
        const float aspect = float(extent.width) / float(extent.height);

        cube.transform().rotation = vlx::math::angleAxis(time, {0.0f, 1.0f, 0.0f});

        auto& camera = editorCamera.getCamera();
        camera.setAspect(aspect);

        const vlx::math::Mat4 viewProjection = camera.getProjectionMatrix() * camera.getViewMatrix();

        commands.bindPipeline(pipelineDesc);

        scene.each<vlx::engine::components::StaticMesh>([&](vlx::engine::Entity entity, vlx::engine::components::StaticMesh& mesh)
        {
            PushConstants push;
            push.mvp = viewProjection * entity.transform().matrix();
            push.textureIndex = textureIndex;
            commands.pushConstants(&push, sizeof(push));
            commands.bindVertexBuffer(*mesh.vertexBuffer);
            commands.bindIndexBuffer(*mesh.indexBuffer);
            commands.drawIndexed(mesh.indexCount);
        });
    };

    renderGraph->addPass(std::move(pass));

    auto editor = vlx::editor::Editor::create(*device, *swapchain, *renderGraph, profiler, *window);

    if(!editor)
        return 1;

    editor->setScene(&scene);

    auto uiPass = std::make_unique<vlx::graph::RenderGraphPass>();
    uiPass->name = "Editor UI";
    uiPass->useDepth = false;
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

            if(window->getCursorMode() == vlx::platform::CursorMode::Locked || !editor->wantsMouse())
                editorCamera.update(window->getInput(), *window, dt);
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