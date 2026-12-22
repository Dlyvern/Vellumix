#ifndef VLX_EDITOR_EDITOR_HPP
#define VLX_EDITOR_EDITOR_HPP

#include "editor_settings.hpp"
#include "imgui_input.hpp"
#include "imgui_pass.hpp"
#include "stats_panel.hpp"

#include "engine/scene.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/window.hpp"

#include <memory>

struct ImGuiContext;

namespace vlx::editor
{
    class Editor
    {
    public:
        static std::unique_ptr<Editor> create(gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, platform::Window& window);
        ~Editor();
        Editor(const Editor&) = delete;
        Editor& operator=(const Editor&) = delete;

        void setScene(engine::Scene* scene);

        void update(float dt);
        void render(gpu::CommandList& commands);

        bool wantsMouse() const;
        bool wantsKeyboard() const;

        const EditorSettings& getSettings() const;

    private:
        Editor(platform::Window& window, ImGuiContext* context, gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler);

        void drawMenuBar();
        void drawPreferences();
        void applyDisplaySettings();

        platform::Window& m_window;
        ImGuiContext* m_context{nullptr};
        gpu::Swapchain& m_swapchain;
        core::CpuProfiler& m_profiler;
        std::unique_ptr<ImguiPass> m_pass;
        ImguiInput m_input;
        StatsPanel m_stats;

        EditorSettings m_settings;

        bool m_wasFocused{false};
        bool m_showStats{true};
        bool m_showPreferences{false};
        bool m_showDemo{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_HPP
