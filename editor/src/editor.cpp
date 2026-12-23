#include "editor.hpp"
#include "editor_style.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/upload.hpp"

#include "imgui.h"
#include "vellumix/core/log.hpp"

#include <algorithm>
#include <chrono>
#include <vector>

namespace vlx::editor
{
    namespace
    {
        const char* presentModeLabel(gpu::PresentMode mode)
        {
            switch(mode)
            {
                case gpu::PresentMode::Fifo: return "Fifo (vsync)";
                case gpu::PresentMode::Mailbox: return "Mailbox (no vsync, no tearing)";
                case gpu::PresentMode::Immediate: return "Immediate (no vsync, may tear)";
            }

            return "Unknown";
        }
    }

    std::unique_ptr<Editor> Editor::create(gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, platform::Window& window, engine::AssetStore& assets)
    {
        IMGUI_CHECKVERSION();

        ImGuiContext* context = ImGui::CreateContext();

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;

        applyVellumStyle(ImGui::GetStyle());

        auto editor = std::unique_ptr<Editor>(new Editor(window, context, device, swapchain, renderGraph, profiler, assets));

        editor->m_pass = ImguiPass::create(device, swapchain.getImageFormat());

        if(!editor->m_pass)
            return nullptr;

        editor->applyDisplaySettings();

        return editor;
    }

    Editor::Editor(platform::Window& window, ImGuiContext* context, gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, engine::AssetStore& assets) :
    m_window(window), m_context(context), m_device(device), m_assets(assets), m_swapchain(swapchain), m_renderGraph(renderGraph), m_profiler(profiler), m_stats(device, renderGraph, profiler)
    {

    }

    const EditorSettings& Editor::getSettings() const
    {
        return m_settings;
    }

    void Editor::applyDisplaySettings()
    {
        m_stats.resetFrameTimes();

        if(m_settings.vsync)
        {
            m_swapchain.setPresentMode(gpu::PresentMode::Fifo);
            return;
        }

        const bool mailbox = m_swapchain.isPresentModeSupported(gpu::PresentMode::Mailbox);
        m_swapchain.setPresentMode(mailbox ? gpu::PresentMode::Mailbox : gpu::PresentMode::Immediate);
    }

    void Editor::drawPreferences()
    {
        ImGui::SetNextWindowSize(ImVec2(380.0f, 0.0f), ImGuiCond_FirstUseEver);

        if(!ImGui::Begin("Preferences", &m_showPreferences))
        {
            ImGui::End();
            return;
        }

        ImGui::SeparatorText("Display");

        if(ImGui::Checkbox("Vsync", &m_settings.vsync))
            applyDisplaySettings();

        ImGui::TextDisabled("Present mode: %s", presentModeLabel(m_swapchain.getPresentMode()));

        ImGui::SetNextItemWidth(160.0f);
        if(ImGui::DragInt("Max FPS", &m_settings.maxFps, 1.0f, 0, 1000, m_settings.maxFps == 0 ? "unlimited" : "%d", ImGuiSliderFlags_AlwaysClamp))
            m_stats.resetFrameTimes();

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("0 = unlimited. Keeps the GPU and fans calm when vsync is off.");

        ImGui::End();
    }

    void Editor::setScene(engine::Scene* scene)
    {
        m_scene = scene;
        m_stats.setScene(scene);
    }

    void Editor::importModel(const std::filesystem::path& path)
    {
        if(!m_scene)
        {
            VLX_WARN("No scene to import {} into", path.string());
            return;
        }

        engine::assets::ModelData model;

        if(!engine::assets::loadModel(path, model))
            return;

        const auto textureStart = std::chrono::steady_clock::now();

        const size_t textureCount = model.texturesData.size();
        std::vector<engine::TextureId> textureIds(textureCount);
        std::vector<bool> hasAlpha(textureCount, false);
        std::vector<bool> used(textureCount, false);

        for(const engine::assets::MaterialData& material : model.materialsData)
        {
            if(material.baseColorTexture < textureCount)
                used[material.baseColorTexture] = true;

            if(material.normalTexture < textureCount)
                used[material.normalTexture] = true;
        }

        size_t loadedTextures = 0;
        uint64_t textureBytes = 0;

        for(size_t i = 0; i < textureCount; ++i)
        {
            if(!used[i])
                continue;

            const engine::assets::TextureRef& ref = model.texturesData[i];

            engine::assets::TextureData data;
            if(!engine::assets::loadTexture(ref.path, data))
                continue;

            auto texture = engine::uploadTexture(m_device, data, ref.srgb);

            if(!texture)
            {
                VLX_ERROR("Failed to upload texture {}", ref.path.string());
                continue;
            }

            textureIds[i] = m_assets.add(std::move(texture));
            hasAlpha[i] = data.format == gpu::Format::BC3Unorm;
            textureBytes += data.bytes.size();
            ++loadedTextures;
        }

        const double textureMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - textureStart).count();

        std::vector<engine::MaterialId> materialIds;
        materialIds.reserve(model.materialsData.size());

        for(const engine::assets::MaterialData& materialData : model.materialsData)
        {
            engine::Material material;
            material.name = materialData.name;
            material.baseColorFactor = materialData.baseColor;
            material.doubleSided = materialData.doubleSided;
            material.alphaMode = materialData.alphaMode;
            material.alphaCutoff = materialData.alphaCutoff;

            if(materialData.baseColorTexture < textureCount)
            {
                material.baseColor = textureIds[materialData.baseColorTexture];

                if(hasAlpha[materialData.baseColorTexture])
                    material.alphaMode = engine::assets::AlphaMode::Mask;
            }

            if(materialData.normalTexture < textureCount)
                material.normal = textureIds[materialData.normalTexture];

            materialIds.push_back(m_assets.add(std::move(material)));
        }

        const auto uploadStart = std::chrono::steady_clock::now();

        std::vector<engine::MeshId> meshIds;
        meshIds.reserve(model.meshes.size());

        for(const engine::assets::MeshData& meshData : model.meshes)
        {
            engine::Mesh mesh;

            if(!engine::uploadMesh(m_device, meshData, materialIds, mesh))
            {
                VLX_ERROR("Failed to import {}", path.string());
                return;
            }

            meshIds.push_back(m_assets.add(std::move(mesh)));
        }

        for(const engine::assets::MeshInstance& instance : model.instances)
        {
            engine::Entity entity = m_scene->createEntity();
            entity.transform().position = instance.position;
            entity.transform().rotation = instance.rotation;
            entity.transform().scale = instance.scale;
            entity.add<engine::components::StaticMesh>(engine::components::StaticMesh{meshIds[instance.meshIndex]});
        }

        const double uploadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - uploadStart).count();

        VLX_INFO("Imported {}: {} meshes, {} instances, {} tris, load {:.1f} ms, upload {:.1f} ms",
            path.filename().string(), model.meshes.size(), model.instances.size(), model.getTriangleCount(), model.loadMs, uploadMs);
        VLX_INFO("Textures: {} loaded, {:.1f} MB, {:.1f} ms", loadedTextures, textureBytes / (1024.0 * 1024.0), textureMs);
        VLX_INFO("Asset store: {} meshes, {} materials, {} textures", m_assets.getMeshCount(), m_assets.getMaterialCount(), m_assets.getTextureCount());
    }

    Editor::~Editor()
    {
        m_pass.reset();
        ImGui::DestroyContext(m_context);
    }

    void Editor::update(float dt)
    {
        const bool focused = m_window.isFocused();
        m_stats.tick(focused && m_wasFocused);
        m_wasFocused = focused;

        m_input.update(m_window, dt);

        ImGui::NewFrame();

        drawMenuBar();

        const ImGuiID dockspace = ImGui::DockSpaceOverViewport();

        drawViewport(dockspace);

        if(m_showStats)
        {
            core::CpuZone zone(m_profiler, "Stats panel");
            m_stats.draw(&m_showStats);
        }

        if(m_showPreferences)
            drawPreferences();

        if(m_showDemo)
            ImGui::ShowDemoWindow(&m_showDemo);

        core::CpuZone zone(m_profiler, "ImGui render");
        ImGui::Render();
    }

    void Editor::render(gpu::CommandList& commands)
    {
        m_pass->render(commands, ImGui::GetDrawData());
    }

    bool Editor::wantsMouse() const
    {
        return ImGui::GetIO().WantCaptureMouse;
    }

    bool Editor::wantsKeyboard() const
    {
        return ImGui::GetIO().WantCaptureKeyboard;
    }

    bool Editor::isViewportHovered() const
    {
        return m_viewportHovered;
    }

    void Editor::setViewport(graph::TargetHandle target)
    {
        m_viewport = target;
    }

    void Editor::drawViewport(unsigned int dockspace)
    {
        m_viewportHovered = false;

        if(!m_viewport.valid())
            return;

        ImGui::SetNextWindowDockID(dockspace, ImGuiCond_FirstUseEver);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        const bool visible = ImGui::Begin("Viewport");
        ImGui::PopStyleVar();

        if(visible)
        {
            const ImVec2 size = ImGui::GetContentRegionAvail();
            const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;

            const gpu::Extent2D extent{
                static_cast<uint32_t>(std::max(size.x * scale.x, 1.0f)),
                static_cast<uint32_t>(std::max(size.y * scale.y, 1.0f))
            };

            m_renderGraph.resizeTarget(m_viewport, extent);

            ImGui::Image(static_cast<ImTextureID>(m_renderGraph.getTextureIndex(m_viewport)), size);

            m_viewportHovered = ImGui::IsItemHovered();

            if(m_viewportHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                ImGui::SetWindowFocus();
        }

        ImGui::End();
    }

    void Editor::drawMenuBar()
    {
        if(!ImGui::BeginMainMenuBar())
            return;

        if(ImGui::BeginMenu("File"))
        {
            if(ImGui::MenuItem("Load fbx", nullptr, nullptr))
            {
                importModel("C:/Users/User/Downloads/EmeraldSquare_v4_1/EmeraldSquare_v4_1/EmeraldSquare_Dusk.fbx");
            }
            ImGui::EndMenu();
        }

        if(ImGui::BeginMenu("Edit"))
        {
            ImGui::MenuItem("Preferences", nullptr, &m_showPreferences);
            ImGui::EndMenu();
        }

        if(ImGui::BeginMenu("View"))
        {
            ImGui::MenuItem("Stats", nullptr, &m_showStats);
            ImGui::MenuItem("ImGui Demo", nullptr, &m_showDemo);
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }

} //namespace vlx::editor
