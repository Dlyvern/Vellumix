#ifndef VLX_ENGINE_FOG_RENDERER_HPP
#define VLX_ENGINE_FOG_RENDERER_HPP

#include "engine/components/fog.hpp"
#include "engine/fog_settings.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string_view>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class FogRenderer
    {
    public:
        static constexpr float k_reach = 64.0f;

        struct View
        {
            math::Mat4 viewProjection{1.0f};
            uint64_t sceneData{0};
            bool sunShadows{false};
            bool lightProbes{false};
            bool lamps{false};
        };

        static std::unique_ptr<FogRenderer> create(gpu::Format colorFormat);
        void preparePipelines(gpu::Device& device) const;

        void setSettings(const FogSettings& settings);
        const FogSettings& getSettings() const;

        void createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth);
        void fill(gpu::CommandList& commands, const components::Fog& fog, const View& view);
        void apply(gpu::CommandList& commands) const;
        uint64_t getData() const;

        void release();
        void resetHistory();

    private:
        struct Cells
        {
            std::array<uint32_t, 3> count{};
            std::array<uint32_t, 2> tileCount{};
            std::array<graph::TargetHandle, 2> pictures;
            graph::TargetHandle average;
            gpu::ComputePipelineDesc pipeline;
            uint32_t lightKind{0};
            bool active{false};
            bool hasHistory{false};
        };

        struct CellsGpuData
        {
            std::array<int32_t, 3> count{};
            uint32_t picture{0};
            std::array<int32_t, 2> tileCount{};
            uint32_t oldPicture{0};
            uint32_t averagePicture{0};
        };

        FogRenderer() = default;

        void chooseCellCounts();
        void createCells(Cells& cells, std::string_view name, gpu::Format format);
        void prepareCells(Cells& cells, bool needed);
        void prepareProbes(bool needed);
        void fillProbes(gpu::CommandList& commands) const;
        void fillCells(gpu::CommandList& commands, Cells& cells) const;
        void dispatch(gpu::CommandList& commands, const gpu::ComputePipelineDesc& pipeline, uint32_t parameter, graph::TargetHandle target, const std::array<uint32_t, 3>& count) const;
        CellsGpuData describeCells(const Cells& cells) const;
        uint64_t writeData(gpu::CommandList& commands, const components::Fog& fog, const View& view) const;

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_color;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_probeLight;
        Cells m_sunCells{.lightKind = 0};
        Cells m_softCells{.lightKind = 1};
        Cells m_lampCells{.lightKind = 2};

        gpu::ComputePipelineDesc m_probePipeline;
        gpu::ComputePipelineDesc m_averagePipeline;
        gpu::GraphicsPipelineDesc m_applyPipeline;

        FogSettings m_settings;
        math::Mat4 m_previousViewProjection{1.0f};
        uint64_t m_data{0};
        uint32_t m_frame{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FOG_RENDERER_HPP
