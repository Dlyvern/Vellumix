#ifndef VLX_ENGINE_AMBIENT_OCCLUSION_HPP
#define VLX_ENGINE_AMBIENT_OCCLUSION_HPP

#include "engine/ambient_occlusion_settings.hpp"
#include "engine/camera.hpp"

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
    class AmbientOcclusion
    {
    public:
        static std::unique_ptr<AmbientOcclusion> create();
        void preparePipelines(gpu::Device& device) const;

        void createTargets(graph::RenderGraph& graph, graph::TargetHandle depth);
        graph::TargetHandle getResult() const;

        void setSettings(const AmbientOcclusionSettings& settings);
        const AmbientOcclusionSettings& getSettings() const;

        [[nodiscard]] bool render(gpu::CommandList& commands, const Camera& camera);
        void releaseTargets();

    private:
        static constexpr uint32_t k_levelCount = 5;
        static constexpr float k_farthestShare = 0.99f;

        struct GpuData;
        struct PushConstants;

        AmbientOcclusion() = default;

        void resizeTargets(gpu::Extent2D full);
        uint64_t writeData(gpu::CommandList& commands, const Camera& camera, gpu::Extent2D full) const;
        bool draw(gpu::CommandList& commands, graph::TargetHandle target, const gpu::GraphicsPipelineDesc& pipeline, const PushConstants& push) const;

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_depth;
        std::array<graph::TargetHandle, k_levelCount> m_levels;
        graph::TargetHandle m_raw;
        graph::TargetHandle m_result;

        gpu::GraphicsPipelineDesc m_depthPipeline;
        gpu::GraphicsPipelineDesc m_occlusionPipeline;
        gpu::GraphicsPipelineDesc m_blurPipeline;

        AmbientOcclusionSettings m_settings;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_AMBIENT_OCCLUSION_HPP
