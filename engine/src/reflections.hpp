#ifndef VLX_ENGINE_REFLECTIONS_HPP
#define VLX_ENGINE_REFLECTIONS_HPP

#include "engine/camera.hpp"
#include "engine/reflection_settings.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class Reflections
    {
    public:
        static std::unique_ptr<Reflections> create(gpu::Format colorFormat);
        static std::vector<gpu::Format> getSurfaceFormats();

        void createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth);
        void setMotion(graph::TargetHandle motion);
        std::vector<graph::TargetHandle> getReadTargets() const;

        [[nodiscard]] bool prepareTargets();
        void releaseTargets();
        void resetHistory();

        void setSettings(const ReflectionSettings& settings);
        const ReflectionSettings& getSettings() const;

        void addSurfaceAttachments(std::vector<gpu::ColorAttachment>& colors) const;
        [[nodiscard]] uint64_t render(gpu::CommandList& commands, const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection);
        void apply(gpu::CommandList& commands, uint64_t data, uint64_t skyData, uint64_t probeData) const;
        void renderView(gpu::CommandList& commands, uint64_t data, bool raysOnly) const;

    private:
        static constexpr uint32_t k_levelCount = 6;

        struct GpuData;

        Reflections() = default;

        static math::Mat4 getCameraToWorld(const Camera& camera);
        static gpu::Extent2D shrink(gpu::Extent2D extent, uint32_t step);
        uint32_t getRayStep() const;
        uint32_t getWorkStep() const;
        std::vector<graph::TargetHandle> getSurfaceTargets() const;
        std::vector<graph::TargetHandle> getRayTargets() const;
        std::vector<graph::TargetHandle> getWorkTargets() const;
        void resize(std::span<const graph::TargetHandle> targets, gpu::Extent2D extent) const;
        bool traceRays(gpu::CommandList& commands, uint64_t data) const;
        bool smoothRays(gpu::CommandList& commands, uint64_t data) const;
        uint64_t writeData(gpu::CommandList& commands, const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection) const;
        bool draw(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const;

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_color;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_motion;
        graph::TargetHandle m_normal;
        graph::TargetHandle m_mirror;
        graph::TargetHandle m_softReflection;
        std::array<graph::TargetHandle, k_levelCount> m_levels;
        graph::TargetHandle m_hit;
        graph::TargetHandle m_ray;
        graph::TargetHandle m_reflected;
        graph::TargetHandle m_length;
        std::array<graph::TargetHandle, 2> m_history;
        std::array<graph::TargetHandle, 2> m_historySurface;

        gpu::GraphicsPipelineDesc m_depthPipeline;
        gpu::GraphicsPipelineDesc m_tracePipeline;
        gpu::GraphicsPipelineDesc m_resolvePipeline;
        gpu::GraphicsPipelineDesc m_blendPipeline;
        gpu::GraphicsPipelineDesc m_blurPipeline;
        gpu::GraphicsPipelineDesc m_applyPipeline;
        gpu::GraphicsPipelineDesc m_viewPipeline;

        ReflectionSettings m_settings;
        math::Mat4 m_previousViewProjection{1.0f};
        math::Mat4 m_previousCameraToWorld{1.0f};
        float m_historyExposure{0.0f};
        uint32_t m_historyIndex{0};
        uint32_t m_frame{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_REFLECTIONS_HPP
