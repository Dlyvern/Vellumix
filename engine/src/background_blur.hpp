#ifndef VLX_ENGINE_BACKGROUND_BLUR_HPP
#define VLX_ENGINE_BACKGROUND_BLUR_HPP

#include "engine/camera.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <span>

namespace vlx::graph
{
    class RenderGraph;
} //namespace vlx::graph

namespace vlx::engine
{
    class BackgroundBlur
    {
    public:
        static constexpr gpu::Format k_scatterFormat = gpu::Format::RGBA16Sfloat;

        static std::unique_ptr<BackgroundBlur> create(gpu::Format colorFormat);
        void preparePipelines(gpu::Device& device) const;

        void createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth);
        void prepareTargets();
        void releaseTargets();

        graph::TargetHandle getScatter() const;
        void render(gpu::CommandList& commands, const Camera& camera) const;

    private:
        static constexpr uint32_t k_levelCount = 10;

        struct Level
        {
            graph::TargetHandle color;
            graph::TargetHandle closeness;
        };

        BackgroundBlur() = default;

        bool copy(gpu::CommandList& commands, const Camera& camera) const;
        bool shrink(gpu::CommandList& commands, const Level& source, const Level& target) const;
        bool draw(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const;
        math::Vec2 getTexelSize(graph::TargetHandle target) const;

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_color;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_scatter;
        std::array<Level, k_levelCount> m_levels;

        gpu::GraphicsPipelineDesc m_copyPipeline;
        gpu::GraphicsPipelineDesc m_shrinkPipeline;
        gpu::GraphicsPipelineDesc m_blurPipeline;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_BACKGROUND_BLUR_HPP
