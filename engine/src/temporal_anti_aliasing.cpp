#include "engine/temporal_anti_aliasing.hpp"

#include "engine/camera.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

namespace vlx::engine
{
    struct TemporalAntiAliasing::SharpenPush
    {
        uint32_t historyTexture{0};
        float sharpness{0.0f};
    };

    struct TemporalAntiAliasing::BlendPush
    {
        uint32_t colorTexture{0};
        uint32_t depthTexture{0};
        uint32_t motionTexture{0};
        uint32_t historyTexture{0};
        math::Vec2 jitter{0.0f};
        float historyScale{0.0f};
    };

    std::unique_ptr<TemporalAntiAliasing> TemporalAntiAliasing::create(gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc blend;
        blend.vertexShader = gpu::loadSpirv(VLX_SHADER_DIR "/fullscreen.vert.spv");
        blend.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/taa.frag.spv");
        blend.colorFormat = colorFormat;
        blend.depthTest = false;
        blend.depthWrite = false;

        gpu::GraphicsPipelineDesc sharpen = blend;
        sharpen.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/taa_sharpen.frag.spv");

        if(blend.vertexShader.empty() || blend.fragmentShader.empty() || sharpen.fragmentShader.empty())
            return nullptr;

        auto antiAliasing = std::unique_ptr<TemporalAntiAliasing>(new TemporalAntiAliasing());
        antiAliasing->m_blendPipeline = std::move(blend);
        antiAliasing->m_sharpenPipeline = std::move(sharpen);
        return antiAliasing;
    }

    void TemporalAntiAliasing::addPasses(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth, graph::TargetHandle motion)
    {
        m_graph = &graph;
        m_color = color;
        m_depth = depth;
        m_motion = motion;

        for(graph::TargetHandle& history : m_history)
            history = graph.createTarget({"TAA history", m_blendPipeline.colorFormat, {1, 1}});

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "TAA";
        pass->reads = {color, depth, motion};
        pass->execute = [this](gpu::CommandList& commands) { render(commands); };
        graph.addPass(std::move(pass));
    }

    void TemporalAntiAliasing::setCamera(const Camera* camera)
    {
        m_camera = camera;
    }

    void TemporalAntiAliasing::setEnabled(bool enabled)
    {
        m_enabled = enabled;
    }

    bool TemporalAntiAliasing::isEnabled() const
    {
        return m_enabled;
    }

    void TemporalAntiAliasing::setSharpness(float sharpness)
    {
        m_sharpness = std::clamp(sharpness, 0.0f, 1.0f);
    }

    float TemporalAntiAliasing::getSharpness() const
    {
        return m_sharpness;
    }

    float TemporalAntiAliasing::getTextureBias() const
    {
        return m_enabled ? -0.5f : 0.0f;
    }

    math::Vec2 TemporalAntiAliasing::getJitter() const
    {
        if(!m_enabled)
            return math::Vec2(0.0f);

        constexpr uint32_t k_shiftCount = 16;

        const auto halton = [](uint32_t index, uint32_t base)
        {
            float result = 0.0f;
            float fraction = 1.0f;

            for(; index > 0; index /= base)
            {
                fraction /= static_cast<float>(base);
                result += fraction * static_cast<float>(index % base);
            }

            return result;
        };

        const uint32_t index = m_frame % k_shiftCount + 1;
        return math::Vec2(halton(index, 2), halton(index, 3)) - 0.5f;
    }

    void TemporalAntiAliasing::render(gpu::CommandList& commands)
    {
        static_assert(offsetof(BlendPush, jitter) == 16 && sizeof(BlendPush) == 28, "BlendPush must match the shader push block");

        const gpu::Extent2D full = m_graph->getExtent(m_color);

        if(!m_enabled || !m_camera || full.width == 0 || full.height == 0)
        {
            resizeHistory({1, 1});
            m_historyExposure = 0.0f;
            return;
        }

        resizeHistory(full);

        const float exposure = m_camera->getExposureScale();

        BlendPush push;
        push.colorTexture = m_graph->getTextureIndex(m_color);
        push.depthTexture = m_graph->getTextureIndex(m_depth);
        push.motionTexture = m_graph->getTextureIndex(m_motion);
        push.historyTexture = m_graph->getTextureIndex(m_history[m_target ^ 1u]);
        push.jitter = getJitter();
        push.historyScale = m_historyExposure > 0.0f ? exposure / m_historyExposure : 0.0f;

        const graph::TargetHandle target = m_history[m_target];

        ++m_frame;
        m_target ^= 1u;
        m_historyExposure = 0.0f;

        if(!draw(commands, target, m_blendPipeline, &push, sizeof(push)))
            return;

        m_historyExposure = exposure;

        const SharpenPush sharpen{m_graph->getTextureIndex(target), m_sharpness};
        draw(commands, m_color, m_sharpenPipeline, &sharpen, sizeof(sharpen));
    }

    void TemporalAntiAliasing::resizeHistory(gpu::Extent2D extent)
    {
        const gpu::Extent2D old = m_graph->getExtent(m_history[0]);

        if(old.width == extent.width && old.height == extent.height)
            return;

        for(const graph::TargetHandle history : m_history)
            m_graph->resizeTarget(history, extent);

        m_historyExposure = 0.0f;
    }

    bool TemporalAntiAliasing::draw(gpu::CommandList& commands, graph::TargetHandle target, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const
    {
        const gpu::TextureHandle texture = m_graph->getTexture(target);

        if(!texture.valid() || !commands.beginRendering(texture, std::nullopt))
            return false;

        commands.bindPipeline(pipeline);
        commands.pushConstants(push, pushSize);
        commands.draw(3);
        commands.endRendering();
        commands.transition(texture, gpu::TextureState::Sampled);

        return true;
    }
} //namespace vlx::engine
