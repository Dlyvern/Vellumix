#ifndef VLX_ENGINE_MOTION_VECTORS_HPP
#define VLX_ENGINE_MOTION_VECTORS_HPP

#include "engine/camera.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class ScreenMotion;

    class MotionVectors
    {
    public:
        static std::unique_ptr<MotionVectors> create(gpu::Format outputFormat);
        void preparePipelines(gpu::Device& device) const;

        MotionVectors(const MotionVectors&) = delete;
        MotionVectors& operator=(const MotionVectors&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle depth);
        void addViewPass(graph::RenderGraph& graph, graph::TargetHandle output, const ScreenMotion& screenMotion);

        graph::TargetHandle getMotionTarget() const;

        void setCamera(const Camera* camera);

        void setEnabled(bool enabled);
        bool isEnabled() const;

        void setVisible(bool visible);
        bool isVisible() const;

    private:
        struct PushConstants;

        MotionVectors() = default;

        void render(gpu::CommandList& commands);
        void renderView(gpu::CommandList& commands) const;

        graph::RenderGraph* m_graph{nullptr};
        gpu::GraphicsPipelineDesc m_pipeline;
        gpu::GraphicsPipelineDesc m_viewPipeline;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_motion;
        const ScreenMotion* m_screenMotion{nullptr};
        const Camera* m_camera{nullptr};
        math::Mat4 m_previousViewProjection{1.0f};
        bool m_enabled{false};
        bool m_visible{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MOTION_VECTORS_HPP
