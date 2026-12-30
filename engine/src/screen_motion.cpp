#include "screen_motion.hpp"

#include "mesh_gpu_data.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <optional>
#include <utility>

namespace vlx::engine
{
    std::unique_ptr<ScreenMotion> ScreenMotion::create()
    {
        gpu::GraphicsPipelineDesc copy;
        copy.vertexShader = gpu::loadShader("fullscreen.vert");
        copy.fragmentShader = gpu::loadShader("screen_motion.frag");
        copy.colorFormat = k_motionFormat;
        copy.extraColorFormats = {k_depthFormat, k_doubtFormat};
        copy.depthTest = false;
        copy.depthWrite = false;

        if(copy.vertexShader.empty() || copy.fragmentShader.empty())
            return nullptr;

        auto screenMotion = std::unique_ptr<ScreenMotion>(new ScreenMotion());
        screenMotion->m_copyPipeline = std::move(copy);
        return screenMotion;
    }

    void ScreenMotion::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_copyPipeline);
    }

    void ScreenMotion::createTargets(graph::RenderGraph& graph, graph::TargetHandle solidDepth, graph::TargetHandle solidMotion)
    {
        m_graph = &graph;
        m_solidDepth = solidDepth;
        m_solidMotion = solidMotion;
        m_motion = graph.createTarget({"Motion with translucent", k_motionFormat, {1, 1}});
        m_depth = graph.createTarget({"Depth with translucent", k_depthFormat, {1, 1}});
        m_doubt = graph.createTarget({"Motion doubt", k_doubtFormat, {1, 1}});
    }

    void ScreenMotion::releaseTargets()
    {
        for(const graph::TargetHandle target : {m_motion, m_depth, m_doubt})
            m_graph->resizeTarget(target, {1, 1});
    }

    void ScreenMotion::showSolidOnly()
    {
        m_showsTranslucent = false;
    }

    bool ScreenMotion::copySolid(gpu::CommandList& commands)
    {
        struct PushConstants
        {
            uint32_t motionTexture{0};
            uint32_t depthTexture{0};
        };

        const gpu::Extent2D extent = m_graph->getExtent(m_solidMotion);

        for(const graph::TargetHandle target : {m_motion, m_depth, m_doubt})
            m_graph->resizeTarget(target, extent);

        for(const graph::TargetHandle target : {m_solidMotion, m_solidDepth})
            commands.transition(m_graph->getTexture(target), gpu::TextureState::Sampled);

        if(!commands.beginRendering(getAttachments()))
            return false;

        const PushConstants push{m_graph->getTextureIndex(m_solidMotion), m_graph->getTextureIndex(m_solidDepth)};

        commands.bindPipeline(m_copyPipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
        commands.endRendering();
        return true;
    }

    std::vector<gpu::ColorAttachment> ScreenMotion::getAttachments() const
    {
        return {{m_graph->getTexture(m_motion), std::nullopt}, {m_graph->getTexture(m_depth), std::nullopt}, {m_graph->getTexture(m_doubt), std::nullopt}};
    }

    void ScreenMotion::showTranslucent(gpu::CommandList& commands)
    {
        for(const graph::TargetHandle target : {m_motion, m_depth, m_doubt})
            commands.transition(m_graph->getTexture(target), gpu::TextureState::Sampled);

        m_showsTranslucent = true;
    }

    std::vector<graph::TargetHandle> ScreenMotion::getReadTargets() const
    {
        return {m_solidDepth, m_solidMotion, m_depth, m_motion, m_doubt};
    }

    graph::TargetHandle ScreenMotion::getDepth() const
    {
        return m_showsTranslucent ? m_depth : m_solidDepth;
    }

    graph::TargetHandle ScreenMotion::getMotion() const
    {
        return m_showsTranslucent ? m_motion : m_solidMotion;
    }

    uint32_t ScreenMotion::getDoubtIndex() const
    {
        return m_showsTranslucent ? m_graph->getTextureIndex(m_doubt) : k_noTexture;
    }

    uint32_t ScreenMotion::getSolidMotionIndex() const
    {
        return m_graph->getTextureIndex(m_solidMotion);
    }
} //namespace vlx::engine
