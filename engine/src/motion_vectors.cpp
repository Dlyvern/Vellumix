#include "engine/motion_vectors.hpp"

#include "screen_motion.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <cstdint>
#include <optional>
#include <utility>

namespace vlx::engine
{
    struct MotionVectors::PushConstants
    {
        math::Mat4 reprojection{1.0f};
        uint32_t depthTexture{0};
    };

    std::unique_ptr<MotionVectors> MotionVectors::create(gpu::Format outputFormat)
    {
        gpu::GraphicsPipelineDesc pipeline;
        pipeline.vertexShader = gpu::loadShader("fullscreen.vert");
        pipeline.fragmentShader = gpu::loadShader("motion_vectors.frag");

        pipeline.colorFormat = gpu::Format::RG16Sfloat;
        pipeline.depthTest = false;
        pipeline.depthWrite = false;

        gpu::GraphicsPipelineDesc view = pipeline;
        view.fragmentShader = gpu::loadShader("motion_view.frag");
        view.colorFormat = outputFormat;

        if(pipeline.vertexShader.empty() || pipeline.fragmentShader.empty() || view.fragmentShader.empty())
            return nullptr;

        auto motionVectors = std::unique_ptr<MotionVectors>(new MotionVectors());
        motionVectors->m_pipeline = std::move(pipeline);
        motionVectors->m_viewPipeline = std::move(view);
        return motionVectors;
    }

    void MotionVectors::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_pipeline);
        device.preparePipeline(m_viewPipeline);
    }

    void MotionVectors::addPasses(graph::RenderGraph& graph, graph::TargetHandle depth)
    {
        m_graph = &graph;
        m_depth = depth;
        m_motion = graph.createTarget({"Motion vectors", m_pipeline.colorFormat, {1, 1}});

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Motion vectors";
        pass->reads = {depth};
        pass->execute = [this](gpu::CommandList& commands) { render(commands); };
        graph.addPass(std::move(pass));
    }

    void MotionVectors::addViewPass(graph::RenderGraph& graph, graph::TargetHandle output, const ScreenMotion& screenMotion)
    {
        m_screenMotion = &screenMotion;

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Motion view";
        pass->color = output;
        pass->reads = screenMotion.getReadTargets();
        pass->execute = [this](gpu::CommandList& commands) { renderView(commands); };
        graph.addPass(std::move(pass));
    }

    graph::TargetHandle MotionVectors::getMotionTarget() const
    {
        return m_motion;
    }

    void MotionVectors::setCamera(const Camera* camera)
    {
        m_camera = camera;
    }

    void MotionVectors::setEnabled(bool enabled)
    {
        m_enabled = enabled;
    }

    bool MotionVectors::isEnabled() const
    {
        return m_enabled;
    }

    void MotionVectors::setVisible(bool visible)
    {
        m_visible = visible;
    }

    bool MotionVectors::isVisible() const
    {
        return m_visible;
    }

    void MotionVectors::render(gpu::CommandList& commands)
    {
        if(!m_camera)
            return;

        const math::Mat4 viewProjection = m_camera->getProjectionMatrix() * m_camera->getViewMatrix();

        PushConstants push;
        push.reprojection = m_previousViewProjection * math::inverse(viewProjection);
        push.depthTexture = m_graph->getTextureIndex(m_depth);

        m_previousViewProjection = viewProjection;

        const bool used = m_enabled || m_visible;
        m_graph->resizeTarget(m_motion, used ? m_graph->getExtent(m_depth) : gpu::Extent2D{1, 1});

        const gpu::TextureHandle motion = m_graph->getTexture(m_motion);

        if(!used || !motion.valid() || !commands.beginRendering(motion, std::nullopt))
            return;

        commands.bindPipeline(m_pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
        commands.endRendering();
    }

    void MotionVectors::renderView(gpu::CommandList& commands) const
    {
        if(!m_camera || !m_visible)
            return;

        const uint32_t motionTexture = m_graph->getTextureIndex(m_screenMotion->getMotion());

        commands.bindPipeline(m_viewPipeline);
        commands.pushConstants(&motionTexture, sizeof(motionTexture));
        commands.draw(3);
    }
} //namespace vlx::engine
