#include "background_picture.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <optional>
#include <span>
#include <utility>

namespace vlx::engine
{
    std::unique_ptr<BackgroundPicture> BackgroundPicture::create(gpu::Format depthFormat)
    {
        gpu::GraphicsPipelineDesc picture;
        picture.vertexShader = gpu::loadShader("fullscreen.vert");
        picture.fragmentShader = gpu::loadShader("background_picture.frag");
        picture.colorFormat = gpu::Format::RGBA16Sfloat;
        picture.depthTest = false;
        picture.depthWrite = false;

        gpu::GraphicsPipelineDesc depth;
        depth.vertexShader = picture.vertexShader;
        depth.fragmentShader = gpu::loadShader("background_depth.frag");
        depth.depthFormat = depthFormat;

        if(picture.vertexShader.empty() || picture.fragmentShader.empty() || depth.fragmentShader.empty())
            return nullptr;

        auto background = std::unique_ptr<BackgroundPicture>(new BackgroundPicture());
        background->m_picturePipeline = std::move(picture);
        background->m_depthPipeline = std::move(depth);
        return background;
    }

    void BackgroundPicture::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_picturePipeline);
        device.preparePipeline(m_depthPipeline);
    }

    void BackgroundPicture::createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth)
    {
        m_graph = &graph;
        m_color = color;
        m_depth = depth;
        m_picture = graph.createTarget({"Background picture", m_picturePipeline.colorFormat, {1, 1}});
        m_surfaces = graph.createTarget({"Background surfaces", m_depthPipeline.depthFormat, {1, 1}});
        m_nearestFaces = graph.createTarget({"Nearest faces", m_depthPipeline.depthFormat, {1, 1}});
    }

    void BackgroundPicture::releaseTargets()
    {
        for(const graph::TargetHandle target : {m_picture, m_surfaces, m_nearestFaces})
            m_graph->resizeTarget(target, {1, 1});
    }

    bool BackgroundPicture::start(gpu::CommandList& commands, const math::Mat4& projection, bool bends)
    {
        const gpu::Extent2D extent = getExtent();

        for(const graph::TargetHandle target : {m_picture, m_surfaces})
            m_graph->resizeTarget(target, extent);

        if(bends)
            m_graph->resizeTarget(m_nearestFaces, extent);

        m_closenessScale = 1.0f / projection[3][2];
        m_changed.assign(1, {0, 0, extent.width, extent.height});

        commands.transition(m_graph->getTexture(m_depth), gpu::TextureState::Sampled);

        if(!beginDepth(commands, m_surfaces, false))
            return false;

        const uint32_t depthTexture = m_graph->getTextureIndex(m_depth);

        commands.bindPipeline(m_depthPipeline);
        commands.setCullMode(gpu::CullMode::None);
        commands.pushConstants(&depthTexture, sizeof(depthTexture));
        commands.draw(3);
        endDepth(commands, m_surfaces);
        return true;
    }

    void BackgroundPicture::markChanged(const gpu::Rect2D& rect)
    {
        if(rect.width > 0 && rect.height > 0)
            m_changed.push_back(rect);
    }

    bool BackgroundPicture::update(gpu::CommandList& commands)
    {
        if(m_changed.empty())
            return true;

        const gpu::TextureHandle picture = m_graph->getTexture(m_picture);
        commands.transition(m_graph->getTexture(m_color), gpu::TextureState::Sampled);

        if(!commands.beginRendering(picture, std::nullopt))
            return false;

        const uint32_t colorTexture = m_graph->getTextureIndex(m_color);

        commands.bindPipeline(m_picturePipeline);
        commands.pushConstants(&colorTexture, sizeof(colorTexture));

        for(const gpu::Rect2D& rect : m_changed)
        {
            commands.setScissor(rect);
            commands.draw(3);
        }

        commands.endRendering();
        commands.transition(picture, gpu::TextureState::Sampled);
        m_changed.clear();
        return true;
    }

    bool BackgroundPicture::beginNearestFaces(gpu::CommandList& commands, const gpu::Rect2D& rect) const
    {
        if(!beginDepth(commands, m_nearestFaces, true))
            return false;

        commands.setScissor(rect);
        commands.clearDepth(rect);
        return true;
    }

    void BackgroundPicture::endNearestFaces(gpu::CommandList& commands) const
    {
        endDepth(commands, m_nearestFaces);
    }

    bool BackgroundPicture::beginSurfaces(gpu::CommandList& commands, const gpu::Rect2D& rect) const
    {
        if(!beginDepth(commands, m_surfaces, true))
            return false;

        commands.setScissor(rect);
        return true;
    }

    void BackgroundPicture::endSurfaces(gpu::CommandList& commands) const
    {
        endDepth(commands, m_surfaces);
    }

    gpu::Extent2D BackgroundPicture::getExtent() const
    {
        return m_graph->getExtent(m_color);
    }

    graph::TargetHandle BackgroundPicture::getNearestFaces() const
    {
        return m_nearestFaces;
    }

    graph::TargetHandle BackgroundPicture::getSurfaces() const
    {
        return m_surfaces;
    }

    uint32_t BackgroundPicture::getPictureIndex() const
    {
        return m_graph->getTextureIndex(m_picture);
    }

    uint32_t BackgroundPicture::getSurfacesIndex() const
    {
        return m_graph->getTextureIndex(m_surfaces);
    }

    uint32_t BackgroundPicture::getNearestFacesIndex() const
    {
        return m_graph->getTextureIndex(m_nearestFaces);
    }

    float BackgroundPicture::getClosenessScale() const
    {
        return m_closenessScale;
    }

    bool BackgroundPicture::beginDepth(gpu::CommandList& commands, graph::TargetHandle target, bool keep) const
    {
        return commands.beginRendering(std::span<const gpu::ColorAttachment>{}, {m_graph->getTexture(target), true, keep});
    }

    void BackgroundPicture::endDepth(gpu::CommandList& commands, graph::TargetHandle target) const
    {
        commands.endRendering();
        commands.transition(m_graph->getTexture(target), gpu::TextureState::Sampled);
    }
} //namespace vlx::engine
