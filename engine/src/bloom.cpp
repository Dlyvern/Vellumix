#include "engine/bloom.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/math.hpp"

#include <algorithm>
#include <cstddef>

namespace vlx::engine
{
    namespace
    {
        struct DownsamplePush
        {
            uint32_t source;
            uint32_t damp;
            math::Vec2 sourceTexel;
            math::Vec2 targetTexel;
        };

        struct UpsamplePush
        {
            uint32_t source;
            float weight;
            math::Vec2 sourceTexel;
            math::Vec2 targetTexel;
        };

        static_assert(offsetof(DownsamplePush, sourceTexel) == 8 && sizeof(DownsamplePush) == 24, "DownsamplePush must match the shader push block");
        static_assert(offsetof(UpsamplePush, sourceTexel) == 8 && sizeof(UpsamplePush) == 24, "UpsamplePush must match the shader push block");

        math::Vec2 texelSize(gpu::Extent2D extent)
        {
            return math::Vec2(1.0f / static_cast<float>(extent.width), 1.0f / static_cast<float>(extent.height));
        }
    } //namespace

    std::unique_ptr<Bloom> Bloom::create(gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc downsample;
        downsample.vertexShader = gpu::loadShader("fullscreen.vert");
        downsample.fragmentShader = gpu::loadShader("bloom_downsample.frag");
        downsample.colorFormat = colorFormat;
        downsample.depthTest = false;
        downsample.depthWrite = false;

        gpu::GraphicsPipelineDesc upsample = downsample;
        upsample.fragmentShader = gpu::loadShader("bloom_upsample.frag");
        upsample.blendMode = gpu::BlendMode::Premultiplied;

        if(downsample.vertexShader.empty() || downsample.fragmentShader.empty() || upsample.fragmentShader.empty())
            return nullptr;

        auto bloom = std::unique_ptr<Bloom>(new Bloom());
        bloom->m_downsamplePipeline = std::move(downsample);
        bloom->m_upsamplePipeline = std::move(upsample);
        return bloom;
    }

    void Bloom::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_downsamplePipeline);
        device.preparePipeline(m_upsamplePipeline);
    }

    void Bloom::addPasses(graph::RenderGraph& graph, graph::TargetHandle color)
    {
        m_graph = &graph;
        m_color = color;

        for(graph::TargetHandle& level : m_levels)
            level = graph.createTarget({"Bloom", m_downsamplePipeline.colorFormat, {1, 1}});

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Bloom";
        pass->reads = {color};
        pass->execute = [this](gpu::CommandList& commands)
        {
            render(commands);
        };

        graph.addPass(std::move(pass));
    }

    void Bloom::setColor(graph::TargetHandle color)
    {
        m_color = color;
    }

    graph::TargetHandle Bloom::getColor() const
    {
        return m_color;
    }

    void Bloom::setVisible(bool visible)
    {
        m_visible = visible;
    }

    bool Bloom::isVisible() const
    {
        return m_visible;
    }

    void Bloom::setSettings(const BloomSettings& settings)
    {
        m_settings = settings;
    }

    const BloomSettings& Bloom::getSettings() const
    {
        return m_settings;
    }

    void Bloom::render(gpu::CommandList& commands)
    {
        const gpu::Extent2D full = m_graph->getExtent(m_color);

        if(!m_settings.enabled || !m_visible || m_settings.strength <= 0.0f || full.width == 0 || full.height == 0)
            return;

        resizeLevels(full);

        if(!downsample(commands, m_color, m_levels[0], true))
            return;

        for(uint32_t level = 1; level < k_levelCount; ++level)
        {
            if(!downsample(commands, m_levels[level - 1], m_levels[level], false))
                return;
        }

        for(uint32_t level = k_levelCount - 1; level > 0; --level)
        {
            if(!upsample(commands, m_levels[level], m_levels[level - 1], m_settings.radius))
                return;
        }

        upsample(commands, m_levels[0], m_color, m_settings.strength);
    }

    void Bloom::resizeLevels(gpu::Extent2D full)
    {
        gpu::Extent2D extent = full;

        for(const graph::TargetHandle level : m_levels)
        {
            extent = {std::max((extent.width + 1) / 2, 1u), std::max((extent.height + 1) / 2, 1u)};
            m_graph->resizeTarget(level, extent);
        }
    }

    bool Bloom::downsample(gpu::CommandList& commands, graph::TargetHandle source, graph::TargetHandle target, bool damp)
    {
        const gpu::TextureHandle texture = m_graph->getTexture(target);

        if(!texture.valid() || !commands.beginRendering(texture, gpu::ClearColor{}))
            return false;

        DownsamplePush push;
        push.source = m_graph->getTextureIndex(source);
        push.damp = damp ? 1u : 0u;
        push.sourceTexel = texelSize(m_graph->getExtent(source));
        push.targetTexel = texelSize(m_graph->getExtent(target));

        commands.bindPipeline(m_downsamplePipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
        commands.endRendering();
        commands.transition(texture, gpu::TextureState::Sampled);

        return true;
    }

    bool Bloom::upsample(gpu::CommandList& commands, graph::TargetHandle source, graph::TargetHandle target, float weight)
    {
        const gpu::TextureHandle texture = m_graph->getTexture(target);

        if(!texture.valid() || !commands.beginRendering(texture, std::nullopt))
            return false;

        UpsamplePush push;
        push.source = m_graph->getTextureIndex(source);
        push.weight = weight;
        push.sourceTexel = texelSize(m_graph->getExtent(source));
        push.targetTexel = texelSize(m_graph->getExtent(target));

        commands.bindPipeline(m_upsamplePipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
        commands.endRendering();
        commands.transition(texture, gpu::TextureState::Sampled);

        return true;
    }
} //namespace vlx::engine
