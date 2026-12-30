#ifndef VLX_ENGINE_SOFT_LIGHT_HPP
#define VLX_ENGINE_SOFT_LIGHT_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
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
    class SceneSurface;

    class SoftLight
    {
    public:
        static constexpr gpu::Format k_savedFormat = gpu::Format::RG11B10Ufloat;

        struct View
        {
            uint64_t rays{0};
            uint64_t scene{0};
            graph::TargetHandle savedReflection;
            graph::TargetHandle savedLight;
        };

        static std::unique_ptr<SoftLight> create(gpu::Format colorFormat);
        void preparePipelines(gpu::Device& device) const;

        void connect(graph::RenderGraph& graph, const SceneSurface& surface, graph::TargetHandle color);
        void render(gpu::CommandList& commands, const View& view) const;

    private:
        using Pipelines = std::array<gpu::GraphicsPipelineDesc, 4>;

        SoftLight() = default;

        graph::RenderGraph* m_graph{nullptr};
        const SceneSurface* m_surface{nullptr};
        graph::TargetHandle m_color;

        Pipelines m_pipelines;
        Pipelines m_subsurfacePipelines;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SOFT_LIGHT_HPP
