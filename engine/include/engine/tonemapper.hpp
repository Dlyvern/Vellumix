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

        void setInput(graph::TargetHandle input);
        graph::TargetHandle getInput() const;

        void setCurve(TonemapCurve curve);
        TonemapCurve getCurve() const;

        void setFxaa(bool enabled);
        bool isFxaa() const;

    private:
        Tonemapper() = default;

        void render(gpu::CommandList& commands);
        bool draw(gpu::CommandList& commands, graph::TargetHandle target, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const;

        graph::RenderGraph* m_graph{nullptr};
        gpu::GraphicsPipelineDesc m_pipeline;
        gpu::GraphicsPipelineDesc m_fxaaPipeline;
        gpu::GraphicsPipelineDesc m_stretchPipeline;
        graph::TargetHandle m_input;
        graph::TargetHandle m_output;
        graph::TargetHandle m_fxaaInput;
        graph::TargetHandle m_stretchInput;
        TonemapCurve m_curve{TonemapCurve::AgX};
        bool m_fxaa{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TONEMAPPER_HPP
