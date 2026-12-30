#ifndef VLX_ENGINE_BOUNCED_LIGHT_HPP
#define VLX_ENGINE_BOUNCED_LIGHT_HPP

#include "engine/bounced_light_settings.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class ScreenRays;

    class BouncedLight
    {
    public:
        static std::unique_ptr<BouncedLight> create(gpu::Format colorFormat);
        void preparePipelines(gpu::Device& device) const;

        void createTargets(graph::RenderGraph& graph, const ScreenRays& rays);
        graph::TargetHandle getSoftLight() const;

        [[nodiscard]] bool prepareTargets();
        void releaseTargets();
        void resetHistory();

        void setSettings(const BouncedLightSettings& settings);
        const BouncedLightSettings& getSettings() const;

        [[nodiscard]] uint64_t render(gpu::CommandList& commands, uint64_t sceneData);
        void apply(gpu::CommandList& commands, uint64_t data, uint32_t hazeTexture, uint32_t occlusionTexture) const;
        void renderView(gpu::CommandList& commands, uint64_t data) const;

    private:
        BouncedLight() = default;

        uint32_t getRayStep() const;
        uint32_t getWorkStep() const;
        std::vector<graph::TargetHandle> getRayTargets() const;
        std::vector<graph::TargetHandle> getWorkTargets() const;
        bool traceRays(gpu::CommandList& commands, uint64_t data, uint64_t sceneData) const;
        bool smoothRays(gpu::CommandList& commands, uint64_t data) const;
        bool blur(gpu::CommandList& commands, uint64_t data, graph::TargetHandle input, graph::TargetHandle output, float radiusShare) const;
        uint64_t writeData(gpu::CommandList& commands) const;

        graph::RenderGraph* m_graph{nullptr};
        const ScreenRays* m_rays{nullptr};
        graph::TargetHandle m_softLight;
        graph::TargetHandle m_hit;
        graph::TargetHandle m_rayLength;
        graph::TargetHandle m_result;
        graph::TargetHandle m_length;
        std::array<graph::TargetHandle, 2> m_history;
        std::array<graph::TargetHandle, 2> m_historySurface;

        gpu::GraphicsPipelineDesc m_tracePipeline;
        gpu::GraphicsPipelineDesc m_gatherPipeline;
        gpu::GraphicsPipelineDesc m_blendPipeline;
        gpu::GraphicsPipelineDesc m_blurPipeline;
        gpu::GraphicsPipelineDesc m_applyPipeline;
        gpu::GraphicsPipelineDesc m_viewPipeline;

        BouncedLightSettings m_settings;
        bool m_hasHistory{false};
        uint32_t m_historyIndex{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_BOUNCED_LIGHT_HPP
