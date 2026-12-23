#ifndef VLX_EDITOR_EDITOR_HPP
#define VLX_EDITOR_EDITOR_HPP

#include "editor_settings.hpp"
#include "imgui_input.hpp"
#include "imgui_pass.hpp"
#include "stats_panel.hpp"

#include "engine/asset_store.hpp"
#include "engine/scene.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/window.hpp"

#include <filesystem>
#include <memory>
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

        void update(float dt);
        void render(gpu::CommandList& commands);

        bool wantsMouse() const;
        bool wantsKeyboard() const;
        bool isViewportHovered() const;

        const EditorSettings& getSettings() const;

    private:
        Editor(platform::Window& window, ImGuiContext* context, gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, engine::AssetStore& assets);

        void drawMenuBar();
        void drawViewport(unsigned int dockspace);
        void drawPreferences();
        void applyDisplaySettings();
        void importModel(const std::filesystem::path& path);

        platform::Window& m_window;
        ImGuiContext* m_context{nullptr};
        gpu::Device& m_device;
        engine::AssetStore& m_assets;
        gpu::Swapchain& m_swapchain;
        graph::RenderGraph& m_renderGraph;
        core::CpuProfiler& m_profiler;
        std::unique_ptr<ImguiPass> m_pass;
        ImguiInput m_input;
        StatsPanel m_stats;

        EditorSettings m_settings;

        engine::Scene* m_scene{nullptr};

        graph::TargetHandle m_viewport;
        bool m_viewportHovered{false};

        bool m_wasFocused{false};
        bool m_showStats{true};
        bool m_showPreferences{false};
        bool m_showDemo{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_HPP
