#include "fog_renderer.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <optional>

namespace vlx::engine
{
    std::unique_ptr<FogRenderer> FogRenderer::create(gpu::Format colorFormat)
    {
        auto renderer = std::unique_ptr<FogRenderer>(new FogRenderer());
        renderer->m_probePipeline.shader = gpu::loadShader("fog_probes.comp");
        renderer->m_sunCells.pipeline.shader = gpu::loadShader("fog_sun.comp");
        renderer->m_softCells.pipeline.shader = gpu::loadShader("fog_soft.comp");
        renderer->m_lampCells.pipeline.shader = gpu::loadShader("fog_lamps.comp");
        renderer->m_averagePipeline.shader = gpu::loadShader("fog_share.comp");

        for(const gpu::ComputePipelineDesc* pipeline : {&renderer->m_probePipeline, &renderer->m_sunCells.pipeline, &renderer->m_softCells.pipeline, &renderer->m_lampCells.pipeline, &renderer->m_averagePipeline})
        {
            if(pipeline->shader.empty())
                return nullptr;
        }

        gpu::GraphicsPipelineDesc& apply = renderer->m_applyPipeline;
        apply.vertexShader = gpu::loadShader("fullscreen.vert");
        apply.fragmentShader = gpu::loadShader("fog_apply.frag");
        apply.colorFormat = colorFormat;
        apply.blendMode = gpu::BlendMode::Premultiplied;
        apply.depthTest = false;
        apply.depthWrite = false;

        if(apply.vertexShader.empty() || apply.fragmentShader.empty())
            return nullptr;

        renderer->chooseCellCounts();
        return renderer;
    }

    void FogRenderer::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::ComputePipelineDesc* pipeline : {&m_probePipeline, &m_sunCells.pipeline, &m_softCells.pipeline, &m_lampCells.pipeline, &m_averagePipeline})
            device.preparePipeline(*pipeline);

        device.preparePipeline(m_applyPipeline);
    }

    void FogRenderer::setSettings(const FogSettings& settings)
    {
        if(settings == m_settings)
            return;

        m_settings = settings;
        chooseCellCounts();
        resetHistory();
    }

    const FogSettings& FogRenderer::getSettings() const
    {
        return m_settings;
    }

    void FogRenderer::chooseCellCounts()
    {
        const auto choose = [](Cells& cells, const std::array<uint32_t, 3>& count, const std::array<uint32_t, 2>& tileCount)
        {
            cells.count = count;
            cells.tileCount = tileCount;
        };

        switch(m_settings.quality)
        {
            case FogQuality::Low:
                choose(m_sunCells, {120, 68, 64}, {8, 8});
                choose(m_softCells, {60, 34, 32}, {8, 4});
                choose(m_lampCells, {120, 68, 32}, {8, 4});
                break;
            case FogQuality::Medium:
                choose(m_sunCells, {160, 90, 64}, {8, 8});
                choose(m_softCells, {80, 45, 32}, {8, 4});
                choose(m_lampCells, {160, 90, 64}, {8, 8});
                break;
            case FogQuality::High:
                choose(m_sunCells, {240, 135, 128}, {16, 8});
                choose(m_softCells, {120, 68, 64}, {8, 8});
                choose(m_lampCells, {240, 135, 64}, {8, 8});
                break;
        }
    }

    void FogRenderer::createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth)
    {
        m_graph = &graph;
        m_color = color;
        m_depth = depth;

        graph::TargetDesc probeLight;
        probeLight.name = "Fog probe light";
        probeLight.format = gpu::Format::RGBA16Sfloat;
        probeLight.extent = {1, 1};
        probeLight.storage = true;
        m_probeLight = graph.createTarget(probeLight);

        createCells(m_sunCells, "Fog sun", gpu::Format::R16Sfloat);
        createCells(m_softCells, "Fog soft light", gpu::Format::RGBA16Sfloat);
        createCells(m_lampCells, "Fog lamps", gpu::Format::RGBA16Sfloat);
    }

    void FogRenderer::createCells(Cells& cells, std::string_view name, gpu::Format format)
    {
        graph::TargetDesc target;
        target.name = name;
        target.format = format;
        target.extent = {1, 1};
        target.storage = true;

        for(graph::TargetHandle& picture : cells.pictures)
            picture = m_graph->createTarget(target);

        cells.average = m_graph->createTarget(target);
    }

    void FogRenderer::fill(gpu::CommandList& commands, const components::Fog& fog, const View& view)
    {
        prepareProbes(view.lightProbes);
        prepareCells(m_sunCells, view.sunShadows);
        prepareCells(m_softCells, view.lightProbes && m_graph->getTexture(m_probeLight).valid());
        prepareCells(m_lampCells, view.lamps);

        m_data = writeData(commands, fog, view);

        if(m_data == 0)
        {
            resetHistory();
            return;
        }

        if(m_softCells.active)
            fillProbes(commands);

        fillCells(commands, m_sunCells);
        fillCells(commands, m_softCells);
        fillCells(commands, m_lampCells);

        m_previousViewProjection = view.viewProjection;
        ++m_frame;
    }

    void FogRenderer::apply(gpu::CommandList& commands) const
    {
        if(m_data == 0 || !commands.beginRendering(m_graph->getTexture(m_color), std::nullopt))
            return;

        commands.bindPipeline(m_applyPipeline);
        commands.pushConstants(&m_data, sizeof(m_data));
        commands.draw(3);
        commands.endRendering();
    }

    uint64_t FogRenderer::getData() const
    {
        return m_data;
    }

    void FogRenderer::release()
    {
        m_data = 0;

        prepareProbes(false);
        prepareCells(m_sunCells, false);
        prepareCells(m_softCells, false);
        prepareCells(m_lampCells, false);
    }

    void FogRenderer::resetHistory()
    {
        m_sunCells.hasHistory = false;
        m_softCells.hasHistory = false;
        m_lampCells.hasHistory = false;
    }

    void FogRenderer::prepareCells(Cells& cells, bool needed)
    {
        const gpu::Extent2D extent = needed ? gpu::Extent2D{cells.count[0] * cells.tileCount[0], cells.count[1] * cells.tileCount[1]} : gpu::Extent2D{1, 1};

        for(const graph::TargetHandle target : {cells.pictures[0], cells.pictures[1], cells.average})
            m_graph->resizeTarget(target, extent);

        cells.active = needed && m_graph->getTexture(cells.pictures[0]).valid() && m_graph->getTexture(cells.pictures[1]).valid() && m_graph->getTexture(cells.average).valid();
        cells.hasHistory = cells.hasHistory && cells.active;
    }

    void FogRenderer::prepareProbes(bool needed)
    {
        constexpr gpu::Extent2D k_probeLightExtent{256, 128};

        m_graph->resizeTarget(m_probeLight, needed ? k_probeLightExtent : gpu::Extent2D{1, 1});
    }

    void FogRenderer::fillProbes(gpu::CommandList& commands) const
    {
        const gpu::Extent2D extent = m_graph->getExtent(m_probeLight);

        dispatch(commands, m_probePipeline, m_graph->getTextureIndex(m_probeLight), m_probeLight, {extent.width, extent.height, 1});
    }

    void FogRenderer::fillCells(gpu::CommandList& commands, Cells& cells) const
    {
        if(!cells.active)
            return;

        dispatch(commands, cells.pipeline, cells.lightKind, cells.pictures[m_frame % 2], cells.count);
        dispatch(commands, m_averagePipeline, cells.lightKind, cells.average, {cells.count[0], cells.count[1], 1});
        cells.hasHistory = true;
    }

    void FogRenderer::dispatch(gpu::CommandList& commands, const gpu::ComputePipelineDesc& pipeline, uint32_t parameter, graph::TargetHandle target, const std::array<uint32_t, 3>& count) const
    {
        constexpr uint32_t k_groupSize = 8;

        struct Push
        {
            uint64_t data{0};
            uint32_t parameter{0};
            uint32_t padding{0};
        };

        const Push push{.data = m_data, .parameter = parameter};

        commands.transition(m_graph->getTexture(target), gpu::TextureState::ComputeWrite);
        commands.bindPipeline(pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.dispatch((count[0] + k_groupSize - 1) / k_groupSize, (count[1] + k_groupSize - 1) / k_groupSize, count[2]);
        commands.transition(m_graph->getTexture(target), gpu::TextureState::Sampled);
    }

    FogRenderer::CellsGpuData FogRenderer::describeCells(const Cells& cells) const
    {
        constexpr uint32_t k_noTexture = 0xFFFFFFFFu;

        CellsGpuData data;
        data.count = {static_cast<int32_t>(cells.count[0]), static_cast<int32_t>(cells.count[1]), static_cast<int32_t>(cells.count[2])};
        data.tileCount = {static_cast<int32_t>(cells.tileCount[0]), static_cast<int32_t>(cells.tileCount[1])};
        data.picture = cells.active ? m_graph->getTextureIndex(cells.pictures[m_frame % 2]) : k_noTexture;
        data.oldPicture = cells.hasHistory ? m_graph->getTextureIndex(cells.pictures[(m_frame + 1) % 2]) : k_noTexture;
        data.averagePicture = cells.active ? m_graph->getTextureIndex(cells.average) : k_noTexture;
        return data;
    }

    uint64_t FogRenderer::writeData(gpu::CommandList& commands, const components::Fog& fog, const View& view) const
    {
        constexpr float k_thinnestFade = 0.01f;
        constexpr float k_strongestGlow = 0.95f;
        constexpr uint32_t k_frameCount = 1024;

        struct FogGpuData
        {
            math::Mat4 worldFromScreen{1.0f};
            math::Vec3 color{1.0f};
            float density{0.0f};
            float height{0.0f};
            float fade{1.0f};
            float sunGlow{0.0f};
            uint32_t depthTexture{0};
            uint64_t scene{0};
            float reach{k_reach};
            uint32_t frame{0};
            math::Mat4 previousScreenFromWorld{1.0f};
            CellsGpuData sunCells;
            CellsGpuData softCells;
            CellsGpuData lampCells;
            uint32_t probeTexture{0};
            uint32_t padding[3]{};
            math::Mat4 screenFromWorld{1.0f};
        };

        static_assert(offsetof(CellsGpuData, picture) == 12 && offsetof(CellsGpuData, tileCount) == 16 && offsetof(CellsGpuData, averagePicture) == 28 && sizeof(CellsGpuData) == 32, "CellsGpuData must match the shader FogCells struct");
        static_assert(offsetof(FogGpuData, color) == 64 && offsetof(FogGpuData, height) == 80 && offsetof(FogGpuData, scene) == 96 && offsetof(FogGpuData, frame) == 108 && offsetof(FogGpuData, previousScreenFromWorld) == 112 && offsetof(FogGpuData, sunCells) == 176 && offsetof(FogGpuData, softCells) == 208 && offsetof(FogGpuData, lampCells) == 240 && offsetof(FogGpuData, probeTexture) == 272 && offsetof(FogGpuData, screenFromWorld) == 288, "FogGpuData must match the shader FogData block");

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(FogGpuData), 16);

        if(!memory.valid())
            return 0;

        FogGpuData data;
        data.worldFromScreen = math::inverse(view.viewProjection);
        data.color = math::min(math::max(fog.color, math::Vec3(0.0f)), math::Vec3(1.0f));
        data.density = fog.density;
        data.height = fog.height;
        data.fade = std::max(fog.fade, k_thinnestFade);
        data.sunGlow = std::clamp(fog.sunGlow, 0.0f, k_strongestGlow);
        data.depthTexture = m_graph->getTextureIndex(m_depth);
        data.scene = view.sceneData;
        data.frame = m_frame % k_frameCount;
        data.previousScreenFromWorld = m_previousViewProjection;
        data.sunCells = describeCells(m_sunCells);
        data.softCells = describeCells(m_softCells);
        data.lampCells = describeCells(m_lampCells);
        data.probeTexture = m_graph->getTextureIndex(m_probeLight);
        data.screenFromWorld = view.viewProjection;

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }
} //namespace vlx::engine
