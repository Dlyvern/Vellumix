#ifndef VLX_EDITOR_EDITOR_HPP
#define VLX_EDITOR_EDITOR_HPP

#include "editor_settings.hpp"
#include "hierarchy_panel.hpp"
#include "history/history.hpp"
#include "inspector_panel.hpp"
#include "imgui_input.hpp"
#include "imgui_pass.hpp"
#include "stats_panel.hpp"

#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/scene.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/window.hpp"

#include <filesystem>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

struct ImGuiContext;

namespace vlx::editor
{
    class Editor
    {
    public:
        static std::unique_ptr<Editor> create(gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, platform::Window& window, engine::AssetStore& assets);
        ~Editor();
        Editor(const Editor&) = delete;
        Editor& operator=(const Editor&) = delete;

        void setScene(engine::Scene* scene);
        void setViewport(graph::TargetHandle target);
        void setCamera(const engine::Camera* camera);
        void setSceneRenderer(const engine::SceneRenderer* sceneRenderer);

        void update(float dt);
        void render(gpu::CommandList& commands);

        bool wantsMouse() const;
        bool wantsKeyboard() const;
        bool isViewportHovered() const;
        engine::Entity getSelected() const;
        void setSelected(engine::Entity entity);

        struct PickRequest
        {
            uint32_t x{0};
            uint32_t y{0};
        };

        std::optional<PickRequest> takePickRequest();
        bool takeFocusRequest();

        const EditorSettings& getSettings() const;
        void setSettings(const EditorSettings& settings);

        engine::Scene* getScene() const;
        history::History& getHistory();

        bool importModel(const std::filesystem::path& path);

        void switchScene(engine::Scene* scene);

    private:
        Editor(platform::Window& window, ImGuiContext* context, gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, engine::AssetStore& assets);

        void drawMenuBar();
        void drawViewport(unsigned int dockspace);
        void drawScenePanels(unsigned int dockspace);
        void handleGizmoKeys();
        void handleHistoryKeys();
        bool drawGizmo(float x, float y, float width, float height);
        void drawPreferences();
        void applyDisplaySettings();

        platform::Window& m_window;
        ImGuiContext* m_context{nullptr};
        gpu::Device& m_device;
        engine::AssetStore& m_assets;
        gpu::Swapchain& m_swapchain;
        graph::RenderGraph& m_renderGraph;
        core::CpuProfiler& m_profiler;
        std::unique_ptr<ImguiPass> m_pass;
        ImguiInput m_input;
        history::History m_history;
        StatsPanel m_stats;
        HierarchyPanel m_hierarchy;
        InspectorPanel m_inspector;

        EditorSettings m_settings;

        engine::Scene* m_scene{nullptr};
        engine::Entity m_selected;

        graph::TargetHandle m_viewport;
        bool m_viewportHovered{false};
        bool m_pickArmed{false};
        std::optional<PickRequest> m_pickRequest;
        bool m_focusRequested{false};
        bool m_focusAfterPick{false};

        enum class GizmoOperation
        {
            Translate,
            Rotate,
            Scale
        };

        const engine::Camera* m_camera{nullptr};
        GizmoOperation m_gizmoOperation{GizmoOperation::Translate};
        bool m_gizmoLocal{false};
        bool m_gizmoHot{false};

        bool m_wasFocused{false};
        bool m_showStats{true};
        bool m_showHierarchy{true};
        bool m_showInspector{true};
        bool m_showPreferences{false};
        bool m_showDemo{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_HPP
