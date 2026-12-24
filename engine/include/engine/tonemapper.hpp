#ifndef VLX_ENGINE_TONEMAPPER_HPP
#define VLX_ENGINE_TONEMAPPER_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <cstdint>
#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    enum class TonemapCurve : uint32_t
    {
        AgX = 0,
        PbrNeutral = 1,
        Clamp = 2
    };

    class Tonemapper
    {
    public:
        static std::unique_ptr<Tonemapper> create(gpu::Format outputFormat);

        Tonemapper(const Tonemapper&) = delete;
        Tonemapper& operator=(const Tonemapper&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle input, graph::TargetHandle output);

        void setCurve(TonemapCurve curve);
        TonemapCurve getCurve() const;

    private:
        Tonemapper() = default;

        void draw(gpu::CommandList& commands, uint32_t inputTexture);

        gpu::GraphicsPipelineDesc m_pipeline;
        graph::TargetHandle m_input;
        TonemapCurve m_curve{TonemapCurve::AgX};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TONEMAPPER_HPP
