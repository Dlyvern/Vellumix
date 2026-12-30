#include "local_exposure.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::engine
{
    std::unique_ptr<LocalExposure> LocalExposure::create()
    {
        auto exposure = std::unique_ptr<LocalExposure>(new LocalExposure());
        exposure->m_gridPipeline.shader = gpu::loadShader("local_exposure_grid.comp");
        exposure->m_smoothPipeline.shader = gpu::loadShader("local_exposure_smooth.comp");
        exposure->m_surroundingsPipeline.shader = gpu::loadShader("local_exposure_surroundings.comp");

        if(exposure->m_gridPipeline.shader.empty() || exposure->m_smoothPipeline.shader.empty() || exposure->m_surroundingsPipeline.shader.empty())
            return nullptr;

        return exposure;
    }

    void LocalExposure::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_gridPipeline);
        device.preparePipeline(m_smoothPipeline);
        device.preparePipeline(m_surroundingsPipeline);
    }

    void LocalExposure::addPasses(graph::RenderGraph& graph, graph::TargetHandle color)
    {
        m_graph = &graph;
        m_color = color;

        graph::TargetDesc grid;
        grid.name = "Local exposure grid";
        grid.format = gpu::Format::RG16Sfloat;
        grid.extent = {1, 1};
        grid.storage = true;
        m_grid = graph.createTarget(grid);
        m_smoothGrid = graph.createTarget(grid);

        graph::TargetDesc surroundings = grid;
        surroundings.name = "Local exposure surroundings";
        surroundings.format = gpu::Format::R16Sfloat;
        m_averages = graph.createTarget(surroundings);
        m_surroundings = graph.createTarget(surroundings);

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Local exposure";
        pass->reads = {color};
        pass->execute = [this](gpu::CommandList& commands) { render(commands); };
        graph.addPass(std::move(pass));
    }

    void LocalExposure::setInput(graph::TargetHandle color)
    {
        m_color = color;
    }

    void LocalExposure::setSettings(const LocalExposureSettings& settings)
    {
        m_settings = settings;
    }

    void LocalExposure::setMapVisible(bool visible)
    {
        m_mapVisible = visible;
    }

    LocalExposure::GpuData LocalExposure::describe() const
    {
        if(!m_active)
            return {};

        GpuData data;
        data.grid = m_graph->getTextureIndex(m_smoothGrid);
        data.surroundings = m_graph->getTextureIndex(m_surroundings);
        data.cellCount = {static_cast<int32_t>(m_cellCount.width), static_cast<int32_t>(m_cellCount.height)};
        data.highlightContrast = m_settings.highlightContrast;
        data.shadowContrast = m_settings.shadowContrast;
        data.detailStrength = m_settings.detailStrength;
        data.showMap = m_mapVisible ? 1u : 0u;
        return data;
    }

    bool LocalExposure::isNeeded() const
    {
        return m_mapVisible || m_settings.changesPicture();
    }

    void LocalExposure::render(gpu::CommandList& commands)
    {
        const gpu::Extent2D picture = m_graph->getExtent(m_color);

        m_active = isNeeded() && picture.width > 0 && picture.height > 0;
        resizeTargets(picture);

        if(!m_active)
            return;

        struct GridPush
        {
            uint32_t source{0};
            uint32_t target{0};
            gpu::Extent2D cellCount;
            uint32_t averages{0};
        };

        const GridPush push{m_graph->getTextureIndex(m_color), m_graph->getTextureIndex(m_grid), m_cellCount, m_graph->getTextureIndex(m_averages)};

        commands.transition(m_graph->getTexture(m_grid), gpu::TextureState::ComputeWrite);
        commands.transition(m_graph->getTexture(m_averages), gpu::TextureState::ComputeWrite);
        commands.bindPipeline(m_gridPipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.dispatch(m_cellCount.width, m_cellCount.height, 1);
        commands.transition(m_graph->getTexture(m_grid), gpu::TextureState::Sampled);
        commands.transition(m_graph->getTexture(m_averages), gpu::TextureState::Sampled);

        smooth(commands, m_smoothPipeline, m_grid, m_smoothGrid);
        smooth(commands, m_surroundingsPipeline, m_averages, m_surroundings);
    }

    void LocalExposure::resizeTargets(gpu::Extent2D picture)
    {
        constexpr uint32_t k_rows = 27;
        constexpr float k_mostColumns = 128.0f;
        constexpr gpu::Extent2D k_unused{1, 1};
        constexpr gpu::Extent2D k_sliceTiles{8, 4};

        if(m_active)
        {
            const float aspect = static_cast<float>(picture.width) / static_cast<float>(picture.height);
            m_cellCount = {static_cast<uint32_t>(std::clamp(std::round(aspect * k_rows), 1.0f, k_mostColumns)), k_rows};
        }

        const gpu::Extent2D grid{m_cellCount.width * k_sliceTiles.width, m_cellCount.height * k_sliceTiles.height};

        m_graph->resizeTarget(m_grid, m_active ? grid : k_unused);
        m_graph->resizeTarget(m_smoothGrid, m_active ? grid : k_unused);
        m_graph->resizeTarget(m_averages, m_active ? m_cellCount : k_unused);
        m_graph->resizeTarget(m_surroundings, m_active ? m_cellCount : k_unused);

        for(const graph::TargetHandle target : {m_grid, m_smoothGrid, m_averages, m_surroundings})
            m_active = m_active && m_graph->getTexture(target).valid();
    }

    void LocalExposure::smooth(gpu::CommandList& commands, const gpu::ComputePipelineDesc& pipeline, graph::TargetHandle source, graph::TargetHandle target) const
    {
        constexpr uint32_t k_groupSize = 8;

        struct SmoothPush
        {
            uint32_t source{0};
            uint32_t target{0};
            gpu::Extent2D cellCount;
        };

        const SmoothPush push{m_graph->getTextureIndex(source), m_graph->getTextureIndex(target), m_cellCount};
        const gpu::Extent2D size = m_graph->getExtent(target);

        commands.transition(m_graph->getTexture(target), gpu::TextureState::ComputeWrite);
        commands.bindPipeline(pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.dispatch((size.width + k_groupSize - 1) / k_groupSize, (size.height + k_groupSize - 1) / k_groupSize, 1);
        commands.transition(m_graph->getTexture(target), gpu::TextureState::Sampled);
    }
} //namespace vlx::engine
