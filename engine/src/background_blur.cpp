#include "background_blur.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/math.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace vlx::engine
{
    std::unique_ptr<BackgroundBlur> BackgroundBlur::create(gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc copy;
        copy.vertexShader = gpu::loadShader("fullscreen.vert");
        copy.fragmentShader = gpu::loadShader("background_copy.frag");
        copy.colorFormat = colorFormat;
        copy.extraColorFormats = {gpu::Format::R16Sfloat};
        copy.depthTest = false;
        copy.depthWrite = false;

        gpu::GraphicsPipelineDesc shrink = copy;
        shrink.fragmentShader = gpu::loadShader("background_shrink.frag");

        gpu::GraphicsPipelineDesc blur = copy;
        blur.fragmentShader = gpu::loadShader("background_blur.frag");
        blur.extraColorFormats.clear();
        blur.blendMode = gpu::BlendMode::Tinted;

        if(copy.vertexShader.empty() || copy.fragmentShader.empty() || shrink.fragmentShader.empty() || blur.fragmentShader.empty())
            return nullptr;

        auto background = std::unique_ptr<BackgroundBlur>(new BackgroundBlur());
        background->m_copyPipeline = std::move(copy);
        background->m_shrinkPipeline = std::move(shrink);
        background->m_blurPipeline = std::move(blur);
        return background;
    }

    void BackgroundBlur::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::GraphicsPipelineDesc* pipeline : {&m_copyPipeline, &m_shrinkPipeline, &m_blurPipeline})
            device.preparePipeline(*pipeline);
    }

    void BackgroundBlur::createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth)
    {
        m_graph = &graph;
        m_color = color;
        m_depth = depth;
        m_scatter = graph.createTarget({"Background scatter", k_scatterFormat, {1, 1}});

        for(Level& level : m_levels)
        {
            level.color = graph.createTarget({"Background color", m_copyPipeline.colorFormat, {1, 1}});
            level.closeness = graph.createTarget({"Background closeness", m_copyPipeline.extraColorFormats.front(), {1, 1}});
        }
    }

    void BackgroundBlur::prepareTargets()
    {
        gpu::Extent2D extent = m_graph->getExtent(m_color);
        m_graph->resizeTarget(m_scatter, extent);

        for(const Level& level : m_levels)
        {
            m_graph->resizeTarget(level.color, extent);
            m_graph->resizeTarget(level.closeness, extent);
            extent = {std::max((extent.width + 1) / 2, 1u), std::max((extent.height + 1) / 2, 1u)};
        }
    }

    void BackgroundBlur::releaseTargets()
    {
        m_graph->resizeTarget(m_scatter, {1, 1});

        for(const Level& level : m_levels)
        {
            m_graph->resizeTarget(level.color, {1, 1});
            m_graph->resizeTarget(level.closeness, {1, 1});
        }
    }

    graph::TargetHandle BackgroundBlur::getScatter() const
    {
        return m_scatter;
    }

    void BackgroundBlur::render(gpu::CommandList& commands, const Camera& camera) const
    {
        struct BlurPush
        {
            math::Vec2 texelSize;
            float pixelsPerRadian;
            uint32_t scatterTexture;
            std::array<uint32_t, k_levelCount> colorTextures;
            std::array<uint32_t, k_levelCount> closenessTextures;
        };

        static_assert(offsetof(BlurPush, colorTextures) == 16 && offsetof(BlurPush, closenessTextures) == 56 && sizeof(BlurPush) == 96, "BlurPush must match the shader push block");

        commands.transition(m_graph->getTexture(m_scatter), gpu::TextureState::Sampled);
        commands.transition(m_graph->getTexture(m_depth), gpu::TextureState::Sampled);
        commands.transition(m_graph->getTexture(m_color), gpu::TextureState::Sampled);

        if(!copy(commands, camera))
            return;

        for(uint32_t level = 1; level < k_levelCount; ++level)
        {
            if(!shrink(commands, m_levels[level - 1], m_levels[level]))
                return;
        }

        BlurPush push;
        push.texelSize = getTexelSize(m_color);
        push.pixelsPerRadian = std::abs(camera.getProjectionMatrix()[1][1]) * 0.5f * static_cast<float>(m_graph->getExtent(m_color).height);
        push.scatterTexture = m_graph->getTextureIndex(m_scatter);

        for(uint32_t level = 0; level < k_levelCount; ++level)
        {
            push.colorTextures[level] = m_graph->getTextureIndex(m_levels[level].color);
            push.closenessTextures[level] = m_graph->getTextureIndex(m_levels[level].closeness);
        }

        static_cast<void>(draw(commands, {&m_color, 1}, m_blurPipeline, &push, sizeof(push)));
    }

    bool BackgroundBlur::copy(gpu::CommandList& commands, const Camera& camera) const
    {
        struct CopyPush
        {
            uint32_t colorTexture;
            uint32_t depthTexture;
            uint32_t scatterTexture;
            float closenessScale;
            float closenessOffset;
        };

        const math::Mat4 projection = camera.getProjectionMatrix();

        CopyPush push;
        push.colorTexture = m_graph->getTextureIndex(m_color);
        push.depthTexture = m_graph->getTextureIndex(m_depth);
        push.scatterTexture = m_graph->getTextureIndex(m_scatter);
        push.closenessScale = 1.0f / projection[3][2];
        push.closenessOffset = projection[2][2] / projection[3][2];

        return draw(commands, std::array{m_levels[0].color, m_levels[0].closeness}, m_copyPipeline, &push, sizeof(push));
    }

    bool BackgroundBlur::shrink(gpu::CommandList& commands, const Level& source, const Level& target) const
    {
        struct ShrinkPush
        {
            uint32_t colorTexture;
            uint32_t closenessTexture;
            math::Vec2 sourceTexel;
            math::Vec2 targetTexel;
        };

        static_assert(offsetof(ShrinkPush, sourceTexel) == 8 && sizeof(ShrinkPush) == 24, "ShrinkPush must match the shader push block");

        ShrinkPush push;
        push.colorTexture = m_graph->getTextureIndex(source.color);
        push.closenessTexture = m_graph->getTextureIndex(source.closeness);
        push.sourceTexel = getTexelSize(source.color);
        push.targetTexel = getTexelSize(target.color);

        return draw(commands, std::array{target.color, target.closeness}, m_shrinkPipeline, &push, sizeof(push));
    }

    bool BackgroundBlur::draw(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const
    {
        std::vector<gpu::ColorAttachment> colors;

        for(const graph::TargetHandle target : targets)
            colors.push_back({m_graph->getTexture(target), std::nullopt});

        if(!commands.beginRendering(colors))
            return false;

        commands.bindPipeline(pipeline);
        commands.pushConstants(push, pushSize);
        commands.draw(3);
        commands.endRendering();

        for(const gpu::ColorAttachment& color : colors)
            commands.transition(color.texture, gpu::TextureState::Sampled);

        return true;
    }

    math::Vec2 BackgroundBlur::getTexelSize(graph::TargetHandle target) const
    {
        const gpu::Extent2D extent = m_graph->getExtent(target);
        return {1.0f / static_cast<float>(extent.width), 1.0f / static_cast<float>(extent.height)};
    }
} //namespace vlx::engine
