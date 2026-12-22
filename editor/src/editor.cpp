#include "editor.hpp"
#include "editor_style.hpp"

#include "imgui.h"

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

    std::unique_ptr<Editor> Editor::create(gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, platform::Window& window)
    {
        IMGUI_CHECKVERSION();

        ImGuiContext* context = ImGui::CreateContext();

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;

        applyVellumStyle(ImGui::GetStyle());

        auto editor = std::unique_ptr<Editor>(new Editor(window, context, device, swapchain, renderGraph, profiler));

        editor->m_pass = ImguiPass::create(device, swapchain.getImageFormat());

        if(!editor->m_pass)
            return nullptr;

        editor->applyDisplaySettings();

        return editor;
    }

    Editor::Editor(platform::Window& window, ImGuiContext* context, gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler) :
    m_window(window), m_context(context), m_swapchain(swapchain), m_profiler(profiler), m_stats(device, renderGraph, profiler)
    {

    }

    const EditorSettings& Editor::getSettings() const
    {
        return m_settings;
    }

    void Editor::applyDisplaySettings()
    {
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
        ImGui::DragInt("Max FPS", &m_settings.maxFps, 1.0f, 0, 1000, m_settings.maxFps == 0 ? "unlimited" : "%d", ImGuiSliderFlags_AlwaysClamp);

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("0 = unlimited. Keeps the GPU and fans calm when vsync is off.");

        ImGui::End();
    }

    void Editor::setScene(engine::Scene* scene)
    {
        m_stats.setScene(scene);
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

        ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);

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

    void Editor::drawMenuBar()
    {
        if(!ImGui::BeginMainMenuBar())
            return;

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
