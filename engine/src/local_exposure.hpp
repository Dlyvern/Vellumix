#ifndef VLX_ENGINE_LOCAL_EXPOSURE_HPP
#define VLX_ENGINE_LOCAL_EXPOSURE_HPP

#include "engine/assets/material_data.hpp"
#include "engine/local_exposure_settings.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <array>
#include <cstdint>
#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class LocalExposure
    {
    public:
        struct GpuData
        {
            uint32_t grid{assets::MaterialData::k_noTexture};
            uint32_t surroundings{assets::MaterialData::k_noTexture};
            std::array<int32_t, 2> cellCount{};
            float highlightContrast{1.0f};
            float shadowContrast{1.0f};
            float detailStrength{1.0f};
            uint32_t showMap{0};
        };

        static std::unique_ptr<LocalExposure> create();

        LocalExposure(const LocalExposure&) = delete;
        LocalExposure& operator=(const LocalExposure&) = delete;

        void preparePipelines(gpu::Device& device) const;
        void addPasses(graph::RenderGraph& graph, graph::TargetHandle color);

        void setInput(graph::TargetHandle color);
        void setSettings(const LocalExposureSettings& settings);
        void setMapVisible(bool visible);

        GpuData describe() const;

    private:
        LocalExposure() = default;

        bool isNeeded() const;
        void render(gpu::CommandList& commands);
        void resizeTargets(gpu::Extent2D picture);
        void smooth(gpu::CommandList& commands, const gpu::ComputePipelineDesc& pipeline, graph::TargetHandle source, graph::TargetHandle target) const;

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_color;
        graph::TargetHandle m_grid;
        graph::TargetHandle m_smoothGrid;
        graph::TargetHandle m_averages;
        graph::TargetHandle m_surroundings;
        gpu::ComputePipelineDesc m_gridPipeline;
        gpu::ComputePipelineDesc m_smoothPipeline;
        gpu::ComputePipelineDesc m_surroundingsPipeline;
        LocalExposureSettings m_settings;
        gpu::Extent2D m_cellCount{1, 1};
        bool m_mapVisible{false};
        bool m_active{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_LOCAL_EXPOSURE_HPP
