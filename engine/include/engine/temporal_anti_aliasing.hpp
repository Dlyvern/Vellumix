#ifndef VLX_ENGINE_TEMPORAL_ANTI_ALIASING_HPP
#define VLX_ENGINE_TEMPORAL_ANTI_ALIASING_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class Camera;
    class ScreenMotion;

    class TemporalAntiAliasing
    {
    public:
        static std::unique_ptr<TemporalAntiAliasing> create(gpu::Format colorFormat);
        void preparePipelines(gpu::Device& device) const;

        TemporalAntiAliasing(const TemporalAntiAliasing&) = delete;
        TemporalAntiAliasing& operator=(const TemporalAntiAliasing&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle color, const ScreenMotion& screenMotion);

        void setCamera(const Camera* camera);
        void resetHistory();

        void setEnabled(bool enabled);
        bool isEnabled() const;

        void setSharpness(float sharpness);
        float getSharpness() const;

        math::Vec2 getJitter() const;
        float getTextureBias() const;

    private:
        struct BlendPush;
        struct SharpenPush;

        TemporalAntiAliasing() = default;

        void render(gpu::CommandList& commands);
        void resizeHistory(gpu::Extent2D extent);
        bool draw(gpu::CommandList& commands, graph::TargetHandle target, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const;

        graph::RenderGraph* m_graph{nullptr};
        const Camera* m_camera{nullptr};
        gpu::GraphicsPipelineDesc m_blendPipeline;
        gpu::GraphicsPipelineDesc m_sharpenPipeline;
        graph::TargetHandle m_color;
        const ScreenMotion* m_screenMotion{nullptr};
        std::array<graph::TargetHandle, 2> m_history;
        uint32_t m_target{0};
        uint32_t m_frame{0};
        float m_historyExposure{0.0f};
        float m_sharpness{0.0f};
        bool m_enabled{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TEMPORAL_ANTI_ALIASING_HPP
