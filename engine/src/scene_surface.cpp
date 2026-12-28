#include "scene_surface.hpp"

#include "vellumix/graph/render_graph.hpp"

#include <algorithm>

namespace vlx::engine
{
    std::vector<gpu::Format> SceneSurface::getFormats(bool withSubsurface)
    {
        std::vector<gpu::Format> formats{gpu::Format::RG16Sfloat, gpu::Format::RGBA8Unorm, gpu::Format::RGBA8Unorm, gpu::Format::RG16Sfloat};

        if(withSubsurface)
            formats.push_back(gpu::Format::RGBA8Unorm);

        return formats;
    }

    void SceneSurface::createTargets(graph::RenderGraph& graph, graph::TargetHandle color)
    {
        const std::vector<gpu::Format> formats = getFormats(true);

        m_graph = &graph;
        m_color = color;
        m_normal = graph.createTarget({"Surface normal", formats[0], {1, 1}});
        m_mirror = graph.createTarget({"Surface mirror", formats[1], {1, 1}});
        m_diffuse = graph.createTarget({"Surface diffuse", formats[2], {1, 1}});
        m_smoothNormal = graph.createTarget({"Surface smooth normal", formats[3], {1, 1}});
        m_subsurface = graph.createTarget({"Surface subsurface", formats[4], {1, 1}});
    }

    std::vector<graph::TargetHandle> SceneSurface::getReadTargets() const
    {
        return {m_normal, m_mirror, m_diffuse, m_smoothNormal, m_subsurface};
    }

    std::vector<graph::TargetHandle> SceneSurface::getUsedTargets() const
    {
        std::vector<graph::TargetHandle> targets = getReadTargets();

        if(!m_hasSubsurface)
            targets.pop_back();

        return targets;
    }

    bool SceneSurface::prepareTargets(bool withSubsurface)
    {
        if(!withSubsurface)
            m_graph->resizeTarget(m_subsurface, {1, 1});

        m_hasSubsurface = withSubsurface;

        const gpu::Extent2D extent = m_graph->getExtent(m_color);
        const std::vector<graph::TargetHandle> targets = getUsedTargets();

        for(const graph::TargetHandle target : targets)
            m_graph->resizeTarget(target, extent);

        return std::ranges::all_of(targets, [this](graph::TargetHandle target) { return m_graph->getTexture(target).valid(); });
    }

    void SceneSurface::releaseTargets()
    {
        for(const graph::TargetHandle target : getReadTargets())
            m_graph->resizeTarget(target, {1, 1});

        m_hasSubsurface = false;
    }

    void SceneSurface::addAttachments(std::vector<gpu::ColorAttachment>& colors) const
    {
        for(const graph::TargetHandle target : getUsedTargets())
            colors.push_back({m_graph->getTexture(target), gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f}});
    }

    bool SceneSurface::hasSubsurface() const
    {
        return m_hasSubsurface;
    }

    uint32_t SceneSurface::getNormalTexture() const
    {
        return m_graph->getTextureIndex(m_normal);
    }

    uint32_t SceneSurface::getMirrorTexture() const
    {
        return m_graph->getTextureIndex(m_mirror);
    }

    uint32_t SceneSurface::getDiffuseTexture() const
    {
        return m_graph->getTextureIndex(m_diffuse);
    }

    uint32_t SceneSurface::getSmoothNormalTexture() const
    {
        return m_graph->getTextureIndex(m_smoothNormal);
    }

    uint32_t SceneSurface::getSubsurfaceTexture() const
    {
        return m_graph->getTextureIndex(m_subsurface);
    }
} //namespace vlx::engine
