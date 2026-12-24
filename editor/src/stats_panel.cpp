#include "stats_panel.hpp"

#include "engine/components/static_mesh.hpp"

#include "imgui.h"

#include <algorithm>
#include <cstdio>

namespace vlx::editor
{
    namespace
    {
        constexpr auto k_refreshInterval = std::chrono::milliseconds(250);
        constexpr float k_graphHeight = 72.0f;
        constexpr float k_graphMinTopMs = 33.4f;
        constexpr float k_targetFrameMs = 1000.0f / 60.0f;

        const ImVec4 k_hitchColor{0.890f, 0.475f, 0.400f, 1.0f};

        struct Bytes
        {
            char text[32];
        };

        Bytes formatBytes(uint64_t bytes)
        {
            Bytes result{};
            const double value = static_cast<double>(bytes);

            if(bytes >= 1024ull * 1024 * 1024)
                std::snprintf(result.text, sizeof(result.text), "%.2f GB", value / (1024.0 * 1024.0 * 1024.0));
            else if(bytes >= 1024ull * 1024)
                std::snprintf(result.text, sizeof(result.text), "%.1f MB", value / (1024.0 * 1024.0));
            else if(bytes >= 1024ull)
                std::snprintf(result.text, sizeof(result.text), "%.1f KB", value / 1024.0);
            else
                std::snprintf(result.text, sizeof(result.text), "%llu B", static_cast<unsigned long long>(bytes));

            return result;
        }

        void labelValue(const char* label, const char* value)
        {
            ImGui::TextDisabled("%s", label);
            ImGui::SameLine(110.0f);
            ImGui::TextUnformatted(value);
        }

        template<typename Zone>
        void drawZoneRows(float frameMs, const std::vector<Zone>& zones, const char* frameTooltip)
        {
            constexpr float k_indent = 12.0f;
            constexpr float k_msColumn = 170.0f;
            constexpr float k_barColumn = 240.0f;

            ImGui::TextDisabled("Frame");
            ImGui::SameLine(110.0f);
            ImGui::Text("%.3f ms", frameMs);

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", frameTooltip);

            for(const Zone& zone : zones)
            {
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + k_indent * static_cast<float>(zone.depth + 1));
                ImGui::TextUnformatted(zone.name.c_str());

                ImGui::SameLine(k_msColumn);
                ImGui::Text("%.3f ms", zone.ms);

                ImGui::SameLine(k_barColumn);
                const float fraction = frameMs > 0.0f ? std::clamp(zone.ms / frameMs, 0.0f, 1.0f) : 0.0f;
                ImGui::ProgressBar(fraction, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 0.6f), "");
            }
        }
    }

    StatsPanel::StatsPanel(gpu::Device& device, graph::RenderGraph& renderGraph, const core::CpuProfiler& profiler) :
    m_device(device), m_renderGraph(renderGraph), m_profiler(profiler)
    {

    }

    void StatsPanel::setScene(engine::Scene* scene)
    {
        m_scene = scene;
    }

    void StatsPanel::setSceneRenderer(const engine::SceneRenderer* sceneRenderer)
    {
        m_sceneRenderer = sceneRenderer;
    }

    void StatsPanel::resetFrameTimes()
    {
        m_timer.reset();
    }

    void StatsPanel::tick(bool record)
    {
        m_timer.tick(record);

        if(!record)
            return;

        if(m_profiler.getLastFrameMs() > 0.0f)
            m_cpuZones.add(m_profiler.getLastFrameMs(), m_profiler.getLastFrame());

        const gpu::FrameStats& frame = m_renderGraph.getLastFrameStats();

        if(frame.gpuTimingAvailable && frame.gpuFrameMs > 0.0f)
            m_gpuZones.add(frame.gpuFrameMs, frame.gpuZones);
    }

    void StatsPanel::refresh()
    {
        const auto now = Clock::now();

        if(m_refreshed && now - m_lastRefresh < k_refreshInterval)
            return;

        m_lastRefresh = now;
        m_refreshed = true;

        m_timer.refresh();

        m_frame = m_renderGraph.getLastFrameStats();
        m_memory = m_device.getMemoryStats();
        m_process = platform::getProcessMemory();

        m_cpuZones.resolve();
        m_gpuZones.resolve();

        m_waitMs = m_frame.fenceWaitMs + m_frame.acquireWaitMs + m_frame.presentWaitMs;
        m_cpuWorkMs = std::max(m_timer.getSample(0) - m_waitMs, 0.0f);

        m_sceneStats = m_sceneRenderer ? m_sceneRenderer->getStats() : engine::SceneRenderer::Stats{};

        m_entityCount = 0;
        m_staticMeshCount = 0;

        if(m_scene)
        {
            m_entityCount = m_scene->getEntityCount();
            m_scene->each<engine::components::StaticMesh>([this](engine::Entity, engine::components::StaticMesh&)
            {
                ++m_staticMeshCount;
            });
        }
    }

    void StatsPanel::draw(bool* open)
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 370.0f, viewport->WorkPos.y + 10.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(360.0f, viewport->WorkSize.y - 20.0f), ImGuiCond_FirstUseEver);

        if(!ImGui::Begin("Stats", open))
        {
            ImGui::End();
            return;
        }

        refresh();

        const FrameTimer::Summary& summary = m_timer.getSummary();

        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.6f);
        ImGui::Text("%.1f ms", summary.p50);
        ImGui::PopFont();

        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%.0f fps", summary.p50 > 0.0f ? 1000.0f / summary.p50 : 0.0f);

        char hitches[32];
        std::snprintf(hitches, sizeof(hitches), "hitches: %u (10 s)", summary.hitches);

        ImGui::SameLine();
        const float hitchesWidth = ImGui::CalcTextSize(hitches).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(ImGui::GetContentRegionAvail().x - hitchesWidth, 0.0f));

        if(summary.hitches > 0)
            ImGui::TextColored(k_hitchColor, "%s", hitches);
        else
            ImGui::TextDisabled("%s", hitches);

        drawFrameGraph();

        ImGui::Text("p50 %.1f   p95 %.1f   p99 %.1f   max %.1f", summary.p50, summary.p95, summary.p99, summary.max);
        ImGui::TextDisabled("CPU work");
        ImGui::SameLine();
        ImGui::Text("%.2f ms", m_cpuWorkMs);
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::TextDisabled("Waiting");
        ImGui::SameLine();
        ImGui::Text("%.2f ms", m_waitMs);

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("fence %.2f ms\nacquire %.2f ms\npresent %.2f ms",
                m_frame.fenceWaitMs, m_frame.acquireWaitMs, m_frame.presentWaitMs);

        drawCpu();
        drawGpu();
        drawMemory();
        drawRendering();
        drawScene();

        ImGui::End();
    }

    void StatsPanel::drawFrameGraph()
    {
        const FrameTimer::Summary& summary = m_timer.getSummary();

        const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 size(width, k_graphHeight);

        ImGui::InvisibleButton("##frames", size);

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const ImGuiStyle& style = ImGui::GetStyle();

        const ImU32 background = ImGui::GetColorU32(ImGuiCol_FrameBg);
        const ImU32 barColor = ImGui::GetColorU32(ImGuiCol_PlotHistogram);
        const ImU32 hitchColor = ImGui::GetColorU32(k_hitchColor);
        const ImU32 guideColor = ImGui::GetColorU32(ImGuiCol_TextDisabled, 0.5f);

        drawList->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), background, style.FrameRounding);

        const float topMs = std::max(k_graphMinTopMs, summary.p99 * 1.25f);
        const float bottom = origin.y + size.y;

        auto yFor = [&](float ms)
        {
            return bottom - std::min(ms / topMs, 1.0f) * size.y;
        };

        const int columns = std::max(static_cast<int>(width), 1);
        const uint32_t count = m_timer.getCount();

        auto valueAtColumn = [&](int column)
        {
            const uint64_t fromRight = static_cast<uint64_t>(columns - 1 - column);
            const auto first = static_cast<uint32_t>(fromRight * FrameTimer::k_capacity / columns);
            const auto last = std::max(first + 1, static_cast<uint32_t>((fromRight + 1) * FrameTimer::k_capacity / columns));

            float value = 0.0f;

            for(uint32_t age = first; age < last && age < count; ++age)
                value = std::max(value, m_timer.getSample(age));

            return value;
        };

        for(int column = 0; column < columns; ++column)
        {
            const float value = valueAtColumn(column);

            if(value <= 0.0f)
                continue;

            const float x = origin.x + static_cast<float>(column) + 0.5f;
            const bool hitch = summary.hitchThreshold > 0.0f && value > summary.hitchThreshold;

            drawList->AddLine(ImVec2(x, bottom), ImVec2(x, yFor(value)), hitch ? hitchColor : barColor);
        }

        const float targetY = yFor(k_targetFrameMs);
        drawList->AddLine(ImVec2(origin.x, targetY), ImVec2(origin.x + size.x, targetY), guideColor);

        if(summary.hitchThreshold > 0.0f && summary.hitchThreshold < topMs)
        {
            const float hitchY = yFor(summary.hitchThreshold);
            drawList->AddLine(ImVec2(origin.x, hitchY), ImVec2(origin.x + size.x, hitchY), ImGui::GetColorU32(ImVec4(k_hitchColor.x, k_hitchColor.y, k_hitchColor.z, 0.35f)));
        }

        char topLabel[16];
        std::snprintf(topLabel, sizeof(topLabel), "%.0f ms", topMs);
        const ImVec2 labelSize = ImGui::CalcTextSize(topLabel);
        drawList->AddText(ImVec2(origin.x + size.x - labelSize.x - 4.0f, origin.y + 2.0f), guideColor, topLabel);

        if(ImGui::IsItemHovered())
        {
            const int column = std::clamp(static_cast<int>(ImGui::GetIO().MousePos.x - origin.x), 0, columns - 1);
            const float value = valueAtColumn(column);

            if(value > 0.0f)
                ImGui::SetTooltip("%.2f ms", value);
        }
    }

    void StatsPanel::drawGpu()
    {
        ImGui::SeparatorText("GPU");

        if(!m_frame.gpuTimingAvailable)
        {
            ImGui::TextDisabled("GPU timing is not supported on this device");
            return;
        }

        drawZoneRows(m_gpuZones.getFrameMs(), m_gpuZones.getZones(),
            "Measured on the GPU, 2 frames behind.\nPasses overlap, so they do not add up exactly.");
    }

    void StatsPanel::drawCpu()
    {
        ImGui::SeparatorText("CPU");

        drawZoneRows(m_cpuZones.getFrameMs(), m_cpuZones.getZones(),
            "From beginFrame to endFrame, previous frame.\nIncludes waiting on fence, acquire and present.");
    }

    void StatsPanel::drawMemory()
    {
        ImGui::SeparatorText("Memory");

        const Bytes workingSet = formatBytes(m_process.workingSet);
        const Bytes privateBytes = formatBytes(m_process.privateBytes);

        labelValue("Working set", workingSet.text);
        labelValue("Private", privateBytes.text);

        for(const gpu::MemoryHeapStats& heap : m_memory.heaps)
        {
            const Bytes usage = formatBytes(heap.usage);
            const Bytes budget = formatBytes(heap.budget);

            char overlay[64];
            std::snprintf(overlay, sizeof(overlay), "%s / %s", usage.text, budget.text);

            const float fraction = heap.budget > 0 ? static_cast<float>(static_cast<double>(heap.usage) / static_cast<double>(heap.budget)) : 0.0f;

            ImGui::TextDisabled("%s", heap.deviceLocal ? "VRAM" : "Shared");
            ImGui::SameLine(110.0f);
            ImGui::ProgressBar(fraction, ImVec2(-FLT_MIN, 0.0f), overlay);
        }

        if(!m_memory.hasBudget)
            ImGui::TextDisabled("budget is estimated, VK_EXT_memory_budget missing");

        const Bytes allocated = formatBytes(m_memory.allocatedBytes);

        char allocations[64];
        std::snprintf(allocations, sizeof(allocations), "%u   %s", m_memory.allocationCount, allocated.text);
        labelValue("Allocations", allocations);
    }

    void StatsPanel::drawRendering()
    {
        ImGui::SeparatorText("Rendering");

        ImGui::Text("Passes %u   Draws %u   Pipeline binds %u", m_frame.passCount, m_frame.drawCalls, m_frame.pipelineBinds);

        const Bytes used = formatBytes(m_frame.frameMemoryUsed);
        const Bytes capacity = formatBytes(m_frame.frameMemoryCapacity);
        const Bytes peak = formatBytes(m_frame.frameMemoryPeak);

        char frameMemory[96];
        std::snprintf(frameMemory, sizeof(frameMemory), "%s / %s   peak %s", used.text, capacity.text, peak.text);
        labelValue("FrameMemory", frameMemory);

        ImGui::Text("Textures %u   Buffers %u   Pipelines %u", m_memory.textureCount, m_memory.bufferCount, m_memory.pipelineCount);
    }

    void StatsPanel::drawScene()
    {
        ImGui::SeparatorText("Scene");

        if(!m_scene)
        {
            ImGui::TextDisabled("No scene");
            return;
        }

        ImGui::Text("Entities %u   Static meshes %u", m_entityCount, m_staticMeshCount);

        if(m_sceneRenderer)
            ImGui::Text("Visible %u / %u   Culled %u", m_sceneStats.visibleObjects, m_sceneStats.objects, m_sceneStats.objects - m_sceneStats.visibleObjects);

        if(m_sceneRenderer)
            ImGui::Text("Shadow casters %u (all cascades)", m_sceneStats.shadowCasters);

        if(m_sceneRenderer)
            ImGui::Text("Lights %u / %u", m_sceneStats.visibleLights, m_sceneStats.lights);
    }

} //namespace vlx::editor
