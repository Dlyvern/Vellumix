#include "editor.hpp"
#include "editor_style.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/components/name.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/upload.hpp"

#include "imgui.h"
#include "imgui_internal.h"
#include "ImGuizmo.h"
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

        void dockOnFirstUse(ImGuiID dockspace, const char* window, ImGuiDir direction, float ratio)
        {
            if(ImGui::FindWindowByName(window) || ImGui::FindWindowSettingsByID(ImHashStr(window)))
                return;

            ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(dockspace);

            if(!central)
                return;

            ImGuiID target = 0;
            ImGuiID rest = 0;
            ImGui::DockBuilderSplitNode(central->ID, direction, ratio, &target, &rest);
            ImGui::DockBuilderDockWindow(window, target);
            ImGui::DockBuilderFinish(dockspace);
        }

        uint32_t findOrmTexture(const engine::assets::MaterialData& material)
        {
            constexpr uint32_t none = engine::assets::MaterialData::k_noTexture;

            const bool hasMetallic = material.metallicTexture != none;
            const bool hasRoughness = material.roughnessTexture != none;

            if(hasMetallic && hasRoughness)
                return material.metallicTexture == material.roughnessTexture ? material.roughnessTexture : none;

            if(hasMetallic || hasRoughness)
                return none;

            return material.specularTexture;
        }
    }

    std::unique_ptr<Editor> Editor::create(gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, platform::Window& window, engine::AssetStore& assets)
    {
        IMGUI_CHECKVERSION();

        ImGuiContext* context = ImGui::CreateContext();

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;

        applyVellumStyle(ImGui::GetStyle());
        applyVellumGizmoStyle(ImGuizmo::GetStyle());

        auto editor = std::unique_ptr<Editor>(new Editor(window, context, device, swapchain, renderGraph, profiler, assets));

        editor->m_pass = ImguiPass::create(device, swapchain.getImageFormat());

        if(!editor->m_pass)
            return nullptr;

        editor->applyDisplaySettings();

        return editor;
    }

    Editor::Editor(platform::Window& window, ImGuiContext* context, gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, engine::AssetStore& assets) : m_window(window), m_context(context), m_device(device), m_assets(assets), m_swapchain(swapchain), m_renderGraph(renderGraph), m_profiler(profiler), m_stats(device, renderGraph, profiler), m_inspector(assets, m_history)
    {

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

    engine::Scene* Editor::getScene() const
    {
        return m_scene;
    }

    history::History& Editor::getHistory()
    {
        return m_history;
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

        ImGui::SeparatorText("Rendering");

        ImGui::SetNextItemWidth(160.0f);
        ImGui::DragFloat("Exposure (EV100)", &m_settings.exposure, 0.05f, -6.0f, 18.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Editor camera exposure. Sunny day ~15, indoors ~7, night ~0.");

        ImGui::SetNextItemWidth(160.0f);
        ImGui::DragFloat("Ambient (lux)", &m_settings.ambient, 50.0f, 0.0f, 100000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Even light from every direction, added to the light of the sky. Keeps the night from going black: ~1. Without a Sky in the scene it is the only ambient light: day ~15000.");

        const char* curves[] = {"AgX", "PBR Neutral", "Clamp"};
        int curve = static_cast<int>(m_settings.tonemapCurve);

        ImGui::SetNextItemWidth(160.0f);
        if(ImGui::Combo("Tonemap", &curve, curves, IM_ARRAYSIZE(curves)))
            m_settings.tonemapCurve = static_cast<engine::TonemapCurve>(curve);

        const char* views[] = {"Lit", "Base color", "Normal", "Roughness", "Metallic", "Occlusion", "Cascades", "Light count"};
        int view = static_cast<int>(m_settings.debugView);

        ImGui::SetNextItemWidth(160.0f);
        if(ImGui::Combo("View", &view, views, IM_ARRAYSIZE(views)))
            m_settings.debugView = static_cast<engine::DebugView>(view);

        ImGui::Checkbox("Cluster lights", &m_settings.lightClustering);

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Off = every pixel checks every visible light. Same picture, only for comparing speed.");

        ImGui::SeparatorText("Sky");

        const char* cloudQualities[] = {"Low", "Medium", "High"};
        int cloudQuality = static_cast<int>(m_settings.sky.cloudQuality);

        ImGui::SetNextItemWidth(160.0f);
        if(ImGui::Combo("Cloud quality", &cloudQuality, cloudQualities, IM_ARRAYSIZE(cloudQualities)))
            m_settings.sky.cloudQuality = static_cast<engine::CloudQuality>(cloudQuality);

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Steps through the cloud layer per pixel: 32, 56 or 96. Clouds are drawn at half resolution.");

        ImGui::Checkbox("Aerial perspective", &m_settings.sky.aerialPerspective);

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Far geometry fades into the colour of the air. Needs a Sky in the scene.");

        ImGui::SeparatorText("Shadows");

        engine::ShadowSettings& shadows = m_settings.shadows;

        ImGui::Checkbox("Sun shadows", &shadows.enabled);

        ImGui::BeginDisabled(!shadows.enabled);

        const char* resolutions[] = {"512", "1024", "2048", "4096"};
        int resolution = 2;

        for(int i = 0; i < IM_ARRAYSIZE(resolutions); ++i)
        {
            if(shadows.resolution == (512u << i))
                resolution = i;
        }

        ImGui::SetNextItemWidth(160.0f);
        if(ImGui::Combo("Resolution", &resolution, resolutions, IM_ARRAYSIZE(resolutions)))
            shadows.resolution = 512u << resolution;

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Per cascade. The atlas holds 4 cascades, so 2048 is a 4096x4096 depth texture (64 MB).");

        ImGui::SetNextItemWidth(160.0f);
        ImGui::DragFloat("Distance", &shadows.distance, 1.0f, 1.0f, 2000.0f, "%.0f m", ImGuiSliderFlags_AlwaysClamp);

        ImGui::SetNextItemWidth(160.0f);
        ImGui::SliderFloat("Split lambda", &shadows.splitLambda, 0.0f, 1.0f, "%.2f");

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("0 = even splits, 1 = logarithmic (more detail near the camera).");

        ImGui::SetNextItemWidth(160.0f);
        ImGui::DragFloat("Normal bias", &shadows.normalBias, 0.05f, 0.0f, 10.0f, "%.2f texels", ImGuiSliderFlags_AlwaysClamp);

        ImGui::SetNextItemWidth(160.0f);
        ImGui::DragFloat("Filter radius", &shadows.filterRadius, 0.05f, 0.0f, 4.0f, "%.2f texels", ImGuiSliderFlags_AlwaysClamp);

        ImGui::EndDisabled();

        ImGui::End();
    }

    void Editor::setScene(engine::Scene* scene)
    {
        m_selected = {};
        switchScene(scene);
        m_history.clear();
    }

    bool Editor::importModel(const std::filesystem::path& path)
    {
        if(!m_scene)
        {
            VLX_WARN("No scene to import {} into", path.string());
            return false;
        }

        engine::assets::ModelData model;

        if(!engine::assets::loadModel(path, model))
            return false;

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

            const uint32_t orm = findOrmTexture(material);

            if(orm < textureCount)
                used[orm] = true;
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

            const uint32_t orm = findOrmTexture(materialData);

            if(orm < textureCount)
            {
                material.orm = textureIds[orm];
                material.metallic = 1.0f;
                material.roughness = 1.0f;
                material.occlusionStrength = materialData.occlusionTexture == orm ? 1.0f : 0.0f;
            }
            else
            {
                material.metallic = materialData.metallicTexture != engine::assets::MaterialData::k_noTexture ? 0.0f : materialData.metallic;
                material.roughness = materialData.roughnessTexture != engine::assets::MaterialData::k_noTexture ? 0.5f : materialData.roughness;
            }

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
                return false;
            }

            meshIds.push_back(m_assets.add(std::move(mesh)));
        }

        for(const engine::assets::MeshInstance& instance : model.instances)
        {
            engine::Entity entity = m_scene->createEntity();
            entity.transform().position = instance.position;
            entity.transform().rotation = instance.rotation;
            entity.transform().scale = instance.scale;
            entity.add<engine::components::Name>(engine::components::Name{instance.name});
            entity.add<engine::components::StaticMesh>(engine::components::StaticMesh{meshIds[instance.meshIndex]});
        }

        const double uploadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - uploadStart).count();

        VLX_INFO("Imported {}: {} meshes, {} instances, {} tris, load {:.1f} ms, upload {:.1f} ms",
            path.filename().string(), model.meshes.size(), model.instances.size(), model.getTriangleCount(), model.loadMs, uploadMs);
        VLX_INFO("Textures: {} loaded, {:.1f} MB, {:.1f} ms", loadedTextures, textureBytes / (1024.0 * 1024.0), textureMs);
        VLX_INFO("Asset store: {} meshes, {} materials, {} textures", m_assets.getMeshCount(), m_assets.getMaterialCount(), m_assets.getTextureCount());

        return true;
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
        ImGuizmo::BeginFrame();

        handleHistoryKeys();
        drawMenuBar();

        const ImGuiID dockspace = ImGui::DockSpaceOverViewport();

        drawViewport(dockspace);
        drawScenePanels(dockspace);

        const bool typing = ImGui::GetIO().WantTextInput;
        const bool flying = m_window.getCursorMode() == platform::CursorMode::Locked;

        if(!typing && !flying && ImGui::IsKeyPressed(ImGuiKey_F, false))
            m_focusRequested = true;

        if(!typing && !flying)
            handleGizmoKeys();

        if(m_showStats)
        {
            core::CpuZone zone(m_profiler, "Stats panel");
            m_stats.draw(&m_showStats);
        }

        if(m_showPreferences)
            drawPreferences();

        if(m_showDemo)
            ImGui::ShowDemoWindow(&m_showDemo);

        m_history.endFrame(ImGui::IsAnyItemActive() || ImGuizmo::IsUsing());

        core::CpuZone zone(m_profiler, "ImGui render");
        ImGui::Render();
    }

    void Editor::switchScene(engine::Scene* scene)
    {
        const engine::Entity selected(scene, m_selected.getId());

        m_scene = scene;
        m_stats.setScene(scene);
        m_hierarchy.setScene(scene);
        m_selected = selected.isValid() ? selected : engine::Entity{};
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

    engine::Entity Editor::getSelected() const
    {
        return m_selected;
    }

    void Editor::setSelected(engine::Entity entity)
    {
        m_selected = entity;

        if(m_focusAfterPick && entity.isValid())
            m_focusRequested = true;

        m_focusAfterPick = false;
    }

    bool Editor::takeFocusRequest()
    {
        const bool requested = m_focusRequested;
        m_focusRequested = false;
        return requested;
    }

    std::optional<Editor::PickRequest> Editor::takePickRequest()
    {
        std::optional<PickRequest> request = m_pickRequest;
        m_pickRequest.reset();
        return request;
    }

    void Editor::setViewport(graph::TargetHandle target)
    {
        m_viewport = target;
    }

    void Editor::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    void Editor::setSceneRenderer(const engine::SceneRenderer* sceneRenderer)
    {
        m_stats.setSceneRenderer(sceneRenderer);
    }

    void Editor::handleGizmoKeys()
    {
        if(ImGui::IsKeyPressed(ImGuiKey_W, false))
            m_gizmoOperation = GizmoOperation::Translate;

        if(ImGui::IsKeyPressed(ImGuiKey_E, false))
            m_gizmoOperation = GizmoOperation::Rotate;

        if(ImGui::IsKeyPressed(ImGuiKey_R, false))
            m_gizmoOperation = GizmoOperation::Scale;

        if(ImGui::IsKeyPressed(ImGuiKey_Q, false))
            m_gizmoLocal = !m_gizmoLocal;
    }

    void Editor::handleHistoryKeys()
    {
        const bool typing = ImGui::GetIO().WantTextInput;
        const bool flying = m_window.getCursorMode() == platform::CursorMode::Locked;

        if(typing || flying)
            return;

        if(ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z))
            m_history.undo();

        if(ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z))
            m_history.redo();
    }

    bool Editor::drawGizmo(float x, float y, float width, float height)
    {
        if(!m_camera || !m_selected.isValid())
            return false;

        engine::components::Transform transform = m_selected.transform();

        math::Mat4 model = transform.matrix();
        const math::Mat4 view = m_camera->getViewMatrix();
        math::Mat4 projection = m_camera->getProjectionMatrix();
        projection[1][1] *= -1.0f;

        ImGuizmo::OPERATION operation = ImGuizmo::TRANSLATE;
        float snapValue = m_settings.translateSnap;

        if(m_gizmoOperation == GizmoOperation::Rotate)
        {
            operation = ImGuizmo::ROTATE;
            snapValue = m_settings.rotateSnap;
        }
        else if(m_gizmoOperation == GizmoOperation::Scale)
        {
            operation = ImGuizmo::SCALE;
            snapValue = m_settings.scaleSnap;
        }

        const float snap[3]{snapValue, snapValue, snapValue};
        const bool snapping = ImGui::GetIO().KeyCtrl;

        ImGuizmo::SetOrthographic(m_camera->getProjectionMode() == engine::Camera::ProjectionMode::Orthographic);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(x, y, width, height);

        if(!ImGuizmo::Manipulate(&view[0][0], &projection[0][0], operation, m_gizmoLocal ? ImGuizmo::LOCAL : ImGuizmo::WORLD, &model[0][0], nullptr, snapping ? snap : nullptr))
            return true;

        const math::Vec3 axisX(model[0]);
        const math::Vec3 axisY(model[1]);
        const math::Vec3 axisZ(model[2]);

        const char* label = "Move";

        switch(m_gizmoOperation)
        {
            case GizmoOperation::Translate:
                transform.position = math::Vec3(model[3]);
                break;

            case GizmoOperation::Rotate:
                transform.rotation = math::normalize(math::toQuat(math::Mat3(math::normalize(axisX), math::normalize(axisY), math::normalize(axisZ))));
                label = "Rotate";
                break;

            case GizmoOperation::Scale:
                transform.scale = math::Vec3(math::length(axisX), math::length(axisY), math::length(axisZ));
                label = "Scale";
                break;
        }

        m_history.set(m_selected, transform, label);

        return true;
    }

    void Editor::drawScenePanels(unsigned int dockspace)
    {
        if(!m_selected.isValid())
            m_selected = {};

        if(m_showHierarchy)
        {
            dockOnFirstUse(dockspace, "Hierarchy", ImGuiDir_Left, 0.2f);
            m_hierarchy.draw(&m_showHierarchy, m_selected);

            if(m_hierarchy.takeFocusRequest())
                m_focusRequested = true;
        }

        if(m_showInspector)
        {
            dockOnFirstUse(dockspace, "Inspector", ImGuiDir_Right, 0.25f);
            m_inspector.draw(&m_showInspector, m_selected);
        }
    }

    void Editor::drawViewport(unsigned int dockspace)
    {
        m_viewportHovered = false;

        if(!m_viewport.valid())
            return;

        ImGui::SetNextWindowDockID(dockspace, ImGuiCond_FirstUseEver);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        const bool visible = ImGui::Begin("Viewport", nullptr, m_gizmoHot ? ImGuiWindowFlags_NoMove : ImGuiWindowFlags_None);
        ImGui::PopStyleVar();

        m_gizmoHot = false;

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

            const bool imageClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
            const ImVec2 imageMin = ImGui::GetItemRectMin();

            if(m_viewportHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                ImGui::SetWindowFocus();

            if(drawGizmo(imageMin.x, imageMin.y, size.x, size.y))
                m_gizmoHot = ImGuizmo::IsOver() || ImGuizmo::IsUsing();

            if(imageClicked && !m_gizmoHot)
                m_pickArmed = true;

            if(m_viewportHovered && !m_gizmoHot && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                m_focusAfterPick = true;

            if(m_pickArmed && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
            {
                m_pickArmed = false;

                const ImGuiIO& io = ImGui::GetIO();
                const bool clicked = m_viewportHovered && io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < 9.0f;

                if(clicked && m_window.getCursorMode() != platform::CursorMode::Locked)
                {
                    const float x = (io.MousePos.x - imageMin.x) * scale.x;
                    const float y = (io.MousePos.y - imageMin.y) * scale.y;

                    if(x >= 0.0f && y >= 0.0f)
                        m_pickRequest = PickRequest{std::min(static_cast<uint32_t>(x), extent.width - 1), std::min(static_cast<uint32_t>(y), extent.height - 1)};
                }

                if(!m_pickRequest)
                    m_focusAfterPick = false;
            }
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
            const std::string undoLabel = m_history.canUndo() ? "Undo " + m_history.getUndoLabel() : std::string("Undo");
            const std::string redoLabel = m_history.canRedo() ? "Redo " + m_history.getRedoLabel() : std::string("Redo");

            if(ImGui::MenuItem((undoLabel + "###Undo").c_str(), "Ctrl+Z", false, m_history.canUndo()))
                m_history.undo();

            if(ImGui::MenuItem((redoLabel + "###Redo").c_str(), "Ctrl+Y", false, m_history.canRedo()))
                m_history.redo();

            ImGui::Separator();
            ImGui::MenuItem("Preferences", nullptr, &m_showPreferences);
            ImGui::EndMenu();
        }

        if(ImGui::BeginMenu("View"))
        {
            ImGui::MenuItem("Hierarchy", nullptr, &m_showHierarchy);
            ImGui::MenuItem("Inspector", nullptr, &m_showInspector);
            ImGui::MenuItem("Stats", nullptr, &m_showStats);
            ImGui::MenuItem("ImGui Demo", nullptr, &m_showDemo);
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }

} //namespace vlx::editor
