#ifndef VLX_ENGINE_REFLECTIONS_HPP
#define VLX_ENGINE_REFLECTIONS_HPP

#include "engine/reflection_settings.hpp"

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

    class Reflections
    {
    public:
        static std::unique_ptr<Reflections> create(gpu::Format colorFormat);
        void preparePipelines(gpu::Device& device) const;

        void createTargets(graph::RenderGraph& graph, const ScreenRays& rays);
        graph::TargetHandle getSoftReflection() const;

        [[nodiscard]] bool prepareTargets();
        void releaseTargets();
        void resetHistory();

        void setSettings(const ReflectionSettings& settings);
        const ReflectionSettings& getSettings() const;

        [[nodiscard]] uint64_t render(gpu::CommandList& commands, uint64_t fogData);
        void apply(gpu::CommandList& commands, uint64_t data, uint32_t hazeTexture) const;
        void renderView(gpu::CommandList& commands, uint64_t data, bool raysOnly) const;

    private:
        Reflections() = default;

        uint32_t getRayStep() const;
        uint32_t getWorkStep() const;
        std::vector<graph::TargetHandle> getRayTargets() const;
        std::vector<graph::TargetHandle> getWorkTargets() const;
        bool drawPasses(gpu::CommandList& commands, uint64_t data, uint64_t fogData) const;
        uint64_t writeData(gpu::CommandList& commands) const;

        graph::RenderGraph* m_graph{nullptr};
        const ScreenRays* m_rays{nullptr};
        graph::TargetHandle m_softReflection;
        graph::TargetHandle m_hit;
        graph::TargetHandle m_ray;
        graph::TargetHandle m_reflected;
        graph::TargetHandle m_length;
        std::array<graph::TargetHandle, 2> m_history;
        std::array<graph::TargetHandle, 2> m_historySurface;

        gpu::GraphicsPipelineDesc m_tracePipeline;
        gpu::GraphicsPipelineDesc m_resolvePipeline;
        gpu::GraphicsPipelineDesc m_blendPipeline;
        gpu::GraphicsPipelineDesc m_blurPipeline;
        gpu::GraphicsPipelineDesc m_applyPipeline;
        gpu::GraphicsPipelineDesc m_viewPipeline;

        ReflectionSettings m_settings;
        bool m_hasHistory{false};
        uint32_t m_historyIndex{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_REFLECTIONS_HPP
