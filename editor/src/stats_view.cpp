#include "stats_view.hpp"

#include "format_bytes.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/scroll_area.hpp"
#include "vellumix/ui/section.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_padding = 12.0f;
        constexpr float k_gap = 8.0f;
        constexpr float k_rowGap = 4.0f;
        constexpr float k_nameWidth = 116.0f;
        constexpr float k_targetFrameMs = 1000.0f / 60.0f;
    } //namespace

    class StatsView::FrameGraph : public ui::Widget
    {
    public:
        explicit FrameGraph(const FrameTimer& timer) : m_timer(timer)
        {

        }

    protected:
        math::Vec2 measure() const override
        {
            return {200.0f, 72.0f};
        }

        void onMouseMove(math::Vec2 position) override
        {
            m_mouse = position.x;
            requestRedraw();
        }

        void onMouseLeave() override
        {
            m_mouse.reset();
            requestRedraw();
        }

        void onDraw(ui::Canvas& canvas) override
        {
            const ui::Theme& theme = getTheme();
            const math::Vec2 size = getSize();
            const FrameTimer::Summary& summary = m_timer.getSummary();
            const float topMs = std::max(k_minTopMs, summary.p99 * 1.25f);
            const auto getTop = [&](float ms) { return size.y * (1.0f - std::min(ms / topMs, 1.0f)); };

            ui::Color guide = theme.textDim;
            guide.a = 128;

            canvas.drawRect({}, size, theme.frame, theme.fieldRadius);

            const uint32_t columns = getColumnCount();

            for(uint32_t column = 0; column < columns; ++column)
            {
                const float ms = getValue(column);

                if(ms <= 0.0f)
                    continue;

                const bool isHitch = summary.hitchThreshold > 0.0f && ms > summary.hitchThreshold;
                const float top = getTop(ms);
                canvas.drawRect({static_cast<float>(column), top}, {1.0f, size.y - top}, isHitch ? theme.warning : theme.accent);
            }

            canvas.drawRect({0.0f, getTop(k_targetFrameMs)}, {size.x, 1.0f}, guide);

            const ui::Font* font = getFont();

            if(!font)
                return;

            const std::string limit = std::format("{:.0f} ms", topMs);
            canvas.drawText(*font, {size.x - font->measure(limit).x - k_textGap, 2.0f}, limit, theme.textDim);

            if(!m_mouse)
                return;

            const auto column = static_cast<uint32_t>(std::clamp(*m_mouse, 0.0f, static_cast<float>(columns - 1)));
            canvas.drawRect({static_cast<float>(column), 0.0f}, {1.0f, size.y}, theme.text);

            if(const float ms = getValue(column); ms > 0.0f)
                canvas.drawText(*font, {k_textGap, 2.0f}, std::format("{:.2f} ms", ms), theme.text);
        }

    private:
        static constexpr float k_minTopMs = 33.4f;
        static constexpr float k_textGap = 4.0f;

        uint32_t getColumnCount() const
        {
            return static_cast<uint32_t>(std::max(getSize().x, 1.0f));
        }

        float getValue(uint32_t column) const
        {
            const uint32_t columns = getColumnCount();
            const uint32_t fromRight = columns - 1 - column;
            const uint32_t first = fromRight * FrameTimer::k_capacity / columns;
            const uint32_t last = std::max(first + 1, (fromRight + 1) * FrameTimer::k_capacity / columns);

            float value = 0.0f;

            for(uint32_t age = first; age < last; ++age)
                value = std::max(value, m_timer.getSample(age));

            return value;
        }

        const FrameTimer& m_timer;
        std::optional<float> m_mouse;
    };

    class StatsView::ZoneList : public ui::Widget
    {
    public:
        template<typename Zone>
        void setZones(const ZoneAverager<Zone>& zones)
        {
            const float frameMs = zones.getFrameMs();
            const size_t count = m_rows.size();

            m_rows.clear();
            m_rows.push_back({"Frame", formatMs(frameMs), 0, std::nullopt});

            for(const Zone& zone : zones.getZones())
            {
                const float share = frameMs > 0.0f ? std::clamp(zone.ms / frameMs, 0.0f, 1.0f) : 0.0f;
                m_rows.push_back({zone.name, formatMs(zone.ms), zone.depth + 1, share});
            }

            if(m_rows.size() == count)
                requestRedraw();
            else
                requestLayout();
        }

    protected:
        math::Vec2 measure() const override
        {
            return {200.0f, static_cast<float>(m_rows.size()) * k_rowHeight};
        }

        void onDraw(ui::Canvas& canvas) override
        {
            const ui::Font* font = getFont();

            if(!font)
                return;

            const ui::Theme& theme = getTheme();
            const float barLeft = getSize().x - k_barWidth;
            const float timeRight = barLeft - k_gap;
            const float nameWidth = std::max(timeRight - k_timeWidth, 0.0f);
            const float textTop = (k_rowHeight - font->getLineHeight()) * 0.5f;
            const float barTop = (k_rowHeight - k_barHeight) * 0.5f;

            for(size_t i = 0; i < m_rows.size(); ++i)
            {
                const Row& row = m_rows[i];
                const float top = static_cast<float>(i) * k_rowHeight;

                canvas.pushClip({0.0f, top}, {nameWidth, k_rowHeight});
                canvas.drawText(*font, {static_cast<float>(row.depth) * k_indent, top + textTop}, row.name, row.share ? theme.text : theme.textDim);
                canvas.popClip();

                canvas.drawText(*font, {timeRight - font->measure(row.time).x, top + textTop}, row.time, theme.text);

                if(!row.share)
                    continue;

                canvas.drawRect({barLeft, top + barTop}, {k_barWidth, k_barHeight}, theme.frame, theme.fieldRadius);
                canvas.drawRect({barLeft, top + barTop}, {k_barWidth * *row.share, k_barHeight}, theme.accent, theme.fieldRadius);
            }
        }

    private:
        static constexpr float k_rowHeight = 20.0f;
        static constexpr float k_indent = 12.0f;
        static constexpr float k_timeWidth = 68.0f;
        static constexpr float k_barWidth = 48.0f;
        static constexpr float k_barHeight = 8.0f;

        struct Row
        {
            std::string name;
            std::string time;
            uint32_t depth{0};
            std::optional<float> share;
        };

        static std::string formatMs(float ms)
        {
            return std::format("{:.3f} ms", ms);
        }

        std::vector<Row> m_rows;
    };

    StatsView::StatsView(StatsData& data, const ui::Font& titleFont) : m_data(data)
    {
        setLayout({ui::Direction::Column});

        auto& area = add<ui::ScrollArea>();
        area.setStretch(1.0f);

        ui::Widget& content = area.getContent();
        content.setLayout({ui::Direction::Column, k_gap, math::Vec2(k_padding)});

        addTimes(content, titleFont);
        addZones(content);
        addMemory(content);
        addRendering(content);
        addScene(content);
    }

    void StatsView::update()
    {
        m_graph->requestRedraw();

        if(!m_data.refresh())
            return;

        showTimes();
        showZones();
        showMemory();
        showRendering();
        showScene();
    }

    ui::Widget& StatsView::addRow(ui::Widget& parent, std::string name)
    {
        auto& row = parent.add<ui::Widget>();
        row.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

        auto& label = row.add<ui::Label>(std::move(name));
        label.setStyle(ui::TextStyle::Dim);
        label.setSize({k_nameWidth, 0.0f});
        return row;
    }

    ui::Label& StatsView::addValue(ui::Widget& parent, std::string name)
    {
        return addRow(parent, std::move(name)).add<ui::Label>("");
    }

    void StatsView::addTimes(ui::Widget& parent, const ui::Font& titleFont)
    {
        auto& header = parent.add<ui::Widget>();
        header.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

        m_frameTime = &header.add<ui::Label>("");
        m_frameTime->setFont(titleFont);
        m_frameRate = &header.add<ui::Label>("");
        m_frameRate->setStyle(ui::TextStyle::Dim);
        header.add<ui::Widget>().setStretch(1.0f);
        m_hitches = &header.add<ui::Label>("");

        m_graph = &parent.add<FrameGraph>(m_data.getTimer());

        auto& values = parent.add<ui::Widget>();
        values.setLayout({ui::Direction::Column, k_rowGap});

        m_percentiles = &values.add<ui::Label>("");
        m_cpuWork = &addValue(values, "CPU work");
        m_waiting = &addValue(values, "Waiting");
        m_waits = &values.add<ui::Label>("");
        m_waits->setStyle(ui::TextStyle::Dim);
    }

    void StatsView::addZones(ui::Widget& parent)
    {
        auto& cpu = parent.add<ui::Section>("CPU");
        m_cpuZones = &cpu.getContent().add<ZoneList>();
        m_cpuZones->setTooltip("From beginFrame to endFrame, previous frame.\nIncludes waiting on fence, acquire and present.");

        auto& gpu = parent.add<ui::Section>("GPU");
        m_gpuZones = &gpu.getContent().add<ZoneList>();
        m_gpuZones->setTooltip("Measured on the GPU, 2 frames behind.\nPasses overlap, so they do not add up exactly.");
        m_gpuNote = &gpu.getContent().add<ui::Label>("GPU timing is not supported on this device");
        m_gpuNote->setStyle(ui::TextStyle::Dim);
    }

    void StatsView::addMemory(ui::Widget& parent)
    {
        ui::Widget& content = parent.add<ui::Section>("Memory").getContent();

        m_workingSet = &addValue(content, "Working set");
        m_privateBytes = &addValue(content, "Private");
        m_heapList = &content.add<ui::Widget>();
        m_heapList->setLayout({ui::Direction::Column, k_rowGap});
        m_budgetNote = &content.add<ui::Label>("The budget is estimated");
        m_budgetNote->setStyle(ui::TextStyle::Dim);
        m_budgetNote->setTooltip("This driver has no VK_EXT_memory_budget.");
        m_allocations = &addValue(content, "Allocations");
        m_modelTextures = &addValue(content, "Model textures");
        m_modelTextures->setTooltip("In video memory now, and what they would take with Texture streaming off.");
    }

    void StatsView::addRendering(ui::Widget& parent)
    {
        ui::Widget& content = parent.add<ui::Section>("Rendering").getContent();

        m_passes = &addValue(content, "Passes");
        m_drawCalls = &addValue(content, "Draw calls");
        m_pipelineBinds = &addValue(content, "Pipeline binds");
        m_frameMemory = &addValue(content, "Frame memory");
        m_textures = &addValue(content, "Textures");
        m_buffers = &addValue(content, "Buffers");
        m_pipelines = &addValue(content, "Pipelines");
    }

    void StatsView::addScene(ui::Widget& parent)
    {
        ui::Widget& content = parent.add<ui::Section>("Scene").getContent();

        m_entities = &addValue(content, "Entities");
        m_staticMeshes = &addValue(content, "Static meshes");
        m_visibleObjects = &addValue(content, "Visible objects");
        m_shadowCasters = &addValue(content, "Shadow casters");
        m_shadowCasters->setTooltip("Objects drawn into the sun shadow, all cascades together.");
        m_lights = &addValue(content, "Visible lights");
        m_shadowedLights = &addValue(content, "Shadowed lights");
    }

    void StatsView::showTimes()
    {
        const FrameTimer::Summary& summary = m_data.getTimer().getSummary();
        const StatsData::Values& values = m_data.getValues();

        m_frameTime->setText(std::format("{:.1f} ms", summary.p50));
        m_frameRate->setText(std::format("{:.0f} fps", summary.p50 > 0.0f ? 1000.0f / summary.p50 : 0.0f));
        m_hitches->setText(std::format("hitches: {} (10 s)", summary.hitches));
        m_hitches->setStyle(summary.hitches > 0 ? ui::TextStyle::Warning : ui::TextStyle::Dim);

        m_percentiles->setText(std::format("p50 {:.1f}   p95 {:.1f}   p99 {:.1f}   max {:.1f}", summary.p50, summary.p95, summary.p99, summary.max));
        m_cpuWork->setText(std::format("{:.2f} ms", values.cpuWorkMs));
        m_waiting->setText(std::format("{:.2f} ms", values.waitMs));
        m_waits->setText(std::format("fence {:.2f}   acquire {:.2f}   present {:.2f}", values.frame.fenceWaitMs, values.frame.acquireWaitMs, values.frame.presentWaitMs));
    }

    void StatsView::showZones()
    {
        const gpu::FrameStats& frame = m_data.getValues().frame;
        const bool isUnsupported = frame.passCount > 0 && !frame.gpuTimingAvailable;

        m_cpuZones->setZones(m_data.getCpuZones());
        m_gpuZones->setZones(m_data.getGpuZones());
        m_gpuZones->setVisible(!isUnsupported);
        m_gpuNote->setVisible(isUnsupported);
    }

    void StatsView::showMemory()
    {
        const StatsData::Values& values = m_data.getValues();
        const std::vector<gpu::MemoryHeapStats>& heaps = values.memory.heaps;

        m_workingSet->setText(formatBytes(values.process.workingSet));
        m_privateBytes->setText(formatBytes(values.process.privateBytes));

        while(m_heaps.size() < heaps.size())
        {
            const bool deviceLocal = heaps[m_heaps.size()].deviceLocal;
            m_heaps.push_back(&addRow(*m_heapList, deviceLocal ? "VRAM" : "Shared").add<ui::ProgressBar>());
            m_heaps.back()->setStretch(1.0f);
        }

        for(size_t i = 0; i < heaps.size(); ++i)
        {
            const double budget = static_cast<double>(heaps[i].budget);
            m_heaps[i]->setValue(budget > 0.0 ? static_cast<float>(static_cast<double>(heaps[i].usage) / budget) : 0.0f);
            m_heaps[i]->setText(std::format("{} / {}", formatBytes(heaps[i].usage), formatBytes(heaps[i].budget)));
        }

        m_budgetNote->setVisible(!values.memory.hasBudget);
        m_allocations->setText(std::format("{}   {}", values.memory.allocationCount, formatBytes(values.memory.allocatedBytes)));
        m_modelTextures->setText(std::format("{} of {}", formatBytes(values.textures.loadedBytes), formatBytes(values.textures.fullBytes)));
    }

    void StatsView::showRendering()
    {
        const gpu::FrameStats& frame = m_data.getValues().frame;
        const gpu::MemoryStats& memory = m_data.getValues().memory;

        m_passes->setText(std::to_string(frame.passCount));
        m_drawCalls->setText(std::to_string(frame.drawCalls));
        m_pipelineBinds->setText(std::to_string(frame.pipelineBinds));
        m_frameMemory->setText(std::format("{} / {}", formatBytes(frame.frameMemoryUsed), formatBytes(frame.frameMemoryCapacity)));
        m_frameMemory->setTooltip(std::format("The most so far: {}", formatBytes(frame.frameMemoryPeak)));
        m_textures->setText(std::to_string(memory.textureCount));
        m_buffers->setText(std::to_string(memory.bufferCount));
        m_pipelines->setText(std::to_string(memory.pipelineCount));
    }

    void StatsView::showScene()
    {
        const StatsData::Values& values = m_data.getValues();
        const engine::SceneRenderer::Stats& rendering = values.rendering;

        m_entities->setText(std::to_string(values.entityCount));
        m_staticMeshes->setText(std::to_string(values.staticMeshCount));
        m_visibleObjects->setText(std::format("{} / {}", rendering.visibleObjects, rendering.objects));
        m_shadowCasters->setText(std::to_string(rendering.shadowCasters));
        m_lights->setText(std::format("{} / {}", rendering.visibleLights, rendering.lights));
        m_shadowedLights->setText(std::format("{} / {}   casters {}", rendering.shadowedLights, rendering.shadowCastingLights, rendering.localShadowCasters));
    }
} //namespace vlx::editor
