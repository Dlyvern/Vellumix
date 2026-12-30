#include "engine/temporal_anti_aliasing.hpp"

#include "engine/camera.hpp"
#include "jitter.hpp"
#include "screen_motion.hpp"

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
        uint32_t doubtTexture{0};
    };

    std::unique_ptr<TemporalAntiAliasing> TemporalAntiAliasing::create(gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc blend;
        blend.vertexShader = gpu::loadShader("fullscreen.vert");
        blend.fragmentShader = gpu::loadShader("taa.frag");
        blend.colorFormat = colorFormat;
        blend.depthTest = false;
        blend.depthWrite = false;

        gpu::GraphicsPipelineDesc sharpen = blend;
        sharpen.fragmentShader = gpu::loadShader("taa_sharpen.frag");

        if(blend.vertexShader.empty() || blend.fragmentShader.empty() || sharpen.fragmentShader.empty())
            return nullptr;

        auto antiAliasing = std::unique_ptr<TemporalAntiAliasing>(new TemporalAntiAliasing());
        antiAliasing->m_blendPipeline = std::move(blend);
        antiAliasing->m_sharpenPipeline = std::move(sharpen);
        return antiAliasing;
    }

    void TemporalAntiAliasing::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_blendPipeline);
        device.preparePipeline(m_sharpenPipeline);
    }

    void TemporalAntiAliasing::addPasses(graph::RenderGraph& graph, graph::TargetHandle color, const ScreenMotion& screenMotion)
    {
        m_graph = &graph;
        m_color = color;
        m_screenMotion = &screenMotion;

        for(graph::TargetHandle& history : m_history)
            history = graph.createTarget({"TAA history", m_blendPipeline.colorFormat, {1, 1}});

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "TAA";
        pass->reads = screenMotion.getReadTargets();
        pass->reads.push_back(color);
        pass->execute = [this](gpu::CommandList& commands) { render(commands); };
        graph.addPass(std::move(pass));
    }

    void TemporalAntiAliasing::setCamera(const Camera* camera)
    {
        m_camera = camera;
    }

    void TemporalAntiAliasing::resetHistory()
    {
        m_historyExposure = 0.0f;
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

        return getPixelShift(m_frame, k_shiftCount);
    }

    void TemporalAntiAliasing::render(gpu::CommandList& commands)
    {
        static_assert(offsetof(BlendPush, jitter) == 16 && offsetof(BlendPush, doubtTexture) == 28 && sizeof(BlendPush) == 32, "BlendPush must match the shader push block");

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
        push.depthTexture = m_graph->getTextureIndex(m_screenMotion->getDepth());
        push.motionTexture = m_graph->getTextureIndex(m_screenMotion->getMotion());
        push.historyTexture = m_graph->getTextureIndex(m_history[m_target ^ 1u]);
        push.jitter = getJitter();
        push.historyScale = m_historyExposure > 0.0f ? exposure / m_historyExposure : 0.0f;
        push.doubtTexture = m_screenMotion->getDoubtIndex();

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
