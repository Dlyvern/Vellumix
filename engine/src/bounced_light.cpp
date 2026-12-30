#include "bounced_light.hpp"

#include "screen_rays.hpp"
#include "soft_light.hpp"

#include "vellumix/graph/render_graph.hpp"

#include <utility>

namespace vlx::engine
{
    std::unique_ptr<BouncedLight> BouncedLight::create(gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc trace = ScreenRays::makePipeline("bounced_light_trace", gpu::Format::RGBA16Sfloat);
        trace.extraColorFormats = {gpu::Format::R16Sfloat};

        gpu::GraphicsPipelineDesc gather = ScreenRays::makePipeline("bounced_light_gather", gpu::Format::RGBA16Sfloat);
        gather.extraColorFormats = {gpu::Format::R16Sfloat};

        gpu::GraphicsPipelineDesc blend = ScreenRays::makePipeline("bounced_light_blend", gpu::Format::RGBA16Sfloat);
        blend.extraColorFormats = {gpu::Format::RG16Sfloat};

        gpu::GraphicsPipelineDesc blur = ScreenRays::makePipeline("bounced_light_blur", gpu::Format::RGBA16Sfloat);
        gpu::GraphicsPipelineDesc view = ScreenRays::makePipeline("bounced_light_view", colorFormat);

        gpu::GraphicsPipelineDesc apply = ScreenRays::makePipeline("bounced_light_apply", colorFormat);
        apply.blendMode = gpu::BlendMode::Premultiplied;

        for(const gpu::GraphicsPipelineDesc* pipeline : {&trace, &gather, &blend, &blur, &apply, &view})
        {
            if(pipeline->vertexShader.empty() || pipeline->fragmentShader.empty())
                return nullptr;
        }

        auto light = std::unique_ptr<BouncedLight>(new BouncedLight());
        light->m_tracePipeline = std::move(trace);
        light->m_gatherPipeline = std::move(gather);
        light->m_blendPipeline = std::move(blend);
        light->m_blurPipeline = std::move(blur);
        light->m_applyPipeline = std::move(apply);
        light->m_viewPipeline = std::move(view);
        return light;
    }

    void BouncedLight::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::GraphicsPipelineDesc* pipeline : {&m_tracePipeline, &m_gatherPipeline, &m_blendPipeline, &m_blurPipeline, &m_applyPipeline, &m_viewPipeline})
            device.preparePipeline(*pipeline);
    }

    void BouncedLight::createTargets(graph::RenderGraph& graph, const ScreenRays& rays)
    {
        m_graph = &graph;
        m_rays = &rays;
        m_softLight = graph.createTarget({"Soft light", SoftLight::k_savedFormat, {1, 1}});
        m_hit = graph.createTarget({"Bounced light hit", m_tracePipeline.colorFormat, {1, 1}});
        m_rayLength = graph.createTarget({"Bounced light ray length", m_tracePipeline.extraColorFormats[0], {1, 1}});
        m_result = graph.createTarget({"Bounced light", m_gatherPipeline.colorFormat, {1, 1}});
        m_length = graph.createTarget({"Bounced light length", m_gatherPipeline.extraColorFormats[0], {1, 1}});

        for(graph::TargetHandle& history : m_history)
            history = graph.createTarget({"Bounced light history", m_blendPipeline.colorFormat, {1, 1}});

        for(graph::TargetHandle& surface : m_historySurface)
            surface = graph.createTarget({"Bounced light history surface", m_blendPipeline.extraColorFormats[0], {1, 1}});
    }

    graph::TargetHandle BouncedLight::getSoftLight() const
    {
        return m_softLight;
    }

    std::vector<graph::TargetHandle> BouncedLight::getRayTargets() const
    {
        return {m_hit, m_rayLength};
    }

    std::vector<graph::TargetHandle> BouncedLight::getWorkTargets() const
    {
        return {m_result, m_length, m_history[0], m_history[1], m_historySurface[0], m_historySurface[1]};
    }

    uint32_t BouncedLight::getRayStep() const
    {
        switch(m_settings.quality)
        {
            case BouncedLightQuality::Low: return 4;
            case BouncedLightQuality::Medium: return 2;
            case BouncedLightQuality::High: return 1;
        }

        return 1;
    }

    uint32_t BouncedLight::getWorkStep() const
    {
        return m_settings.quality == BouncedLightQuality::High ? 1 : 2;
    }

    bool BouncedLight::prepareTargets()
    {
        const gpu::Extent2D full = m_rays->getExtent();
        const gpu::Extent2D work = ScreenRays::shrink(full, getWorkStep());
        const gpu::Extent2D old = m_graph->getExtent(m_history[0]);

        if(old.width != work.width || old.height != work.height)
            resetHistory();

        m_graph->resizeTarget(m_softLight, full);
        m_rays->resize(getRayTargets(), ScreenRays::shrink(full, getRayStep()));
        m_rays->resize(getWorkTargets(), work);

        return m_graph->getTexture(m_softLight).valid();
    }

    void BouncedLight::releaseTargets()
    {
        constexpr gpu::Extent2D k_unused{1, 1};

        m_graph->resizeTarget(m_softLight, k_unused);
        m_rays->resize(getRayTargets(), k_unused);
        m_rays->resize(getWorkTargets(), k_unused);
        resetHistory();
    }

    void BouncedLight::resetHistory()
    {
        m_hasHistory = false;
    }

    void BouncedLight::setSettings(const BouncedLightSettings& settings)
    {
        m_settings = settings;
    }

    const BouncedLightSettings& BouncedLight::getSettings() const
    {
        return m_settings;
    }

    uint64_t BouncedLight::render(gpu::CommandList& commands, uint64_t sceneData)
    {
        const uint64_t data = sceneData != 0 ? writeData(commands) : 0;

        m_hasHistory = data != 0 && traceRays(commands, data, sceneData) && smoothRays(commands, data);

        if(!m_hasHistory)
            return 0;

        m_historyIndex ^= 1u;
        return data;
    }

    bool BouncedLight::traceRays(gpu::CommandList& commands, uint64_t data, uint64_t sceneData) const
    {
        const uint64_t push[]{data, sceneData};
        return m_rays->draw(commands, getRayTargets(), m_tracePipeline, push, sizeof(push));
    }

    bool BouncedLight::smoothRays(gpu::CommandList& commands, uint64_t data) const
    {
        constexpr float k_secondBlurShare = 0.5f;

        const graph::TargetHandle fresh = m_history[m_historyIndex];
        const graph::TargetHandle spare = m_history[m_historyIndex ^ 1u];
        const graph::TargetHandle gathered[]{m_result, m_length};
        const graph::TargetHandle blended[]{fresh, m_historySurface[m_historyIndex]};

        return m_rays->draw(commands, gathered, m_gatherPipeline, &data, sizeof(data))
            && m_rays->draw(commands, blended, m_blendPipeline, &data, sizeof(data))
            && blur(commands, data, fresh, spare, 1.0f)
            && blur(commands, data, spare, m_result, k_secondBlurShare);
    }

    bool BouncedLight::blur(gpu::CommandList& commands, uint64_t data, graph::TargetHandle input, graph::TargetHandle output, float radiusShare) const
    {
        struct BlurPush
        {
            uint64_t data{0};
            uint32_t inputTexture{0};
            float radiusShare{1.0f};
        };

        const BlurPush push{data, m_graph->getTextureIndex(input), radiusShare};
        return m_rays->draw(commands, {&output, 1}, m_blurPipeline, &push, sizeof(push));
    }

    void BouncedLight::apply(gpu::CommandList& commands, uint64_t data, uint32_t hazeTexture, uint32_t occlusionTexture) const
    {
        struct ApplyPush
        {
            uint64_t rays{0};
            uint32_t hazeTexture{0};
            uint32_t occlusionTexture{0};
        };

        const ApplyPush push{data, hazeTexture, occlusionTexture};
        m_rays->drawOnColor(commands, m_applyPipeline, &push, sizeof(push));
    }

    void BouncedLight::renderView(gpu::CommandList& commands, uint64_t data) const
    {
        m_rays->drawOnColor(commands, m_viewPipeline, &data, sizeof(data));
    }

    uint64_t BouncedLight::writeData(gpu::CommandList& commands) const
    {
        ScreenRays::Data data = m_rays->makeData(getRayStep(), getWorkStep(), m_hasHistory);
        data.softLightTexture = m_graph->getTextureIndex(m_softLight);
        data.hitTexture = m_graph->getTextureIndex(m_hit);
        data.rayTexture = m_graph->getTextureIndex(m_rayLength);
        data.resultTexture = m_graph->getTextureIndex(m_result);
        data.lengthTexture = m_graph->getTextureIndex(m_length);
        data.oldHistoryTexture = m_graph->getTextureIndex(m_history[m_historyIndex ^ 1u]);
        data.oldSurfaceTexture = m_graph->getTextureIndex(m_historySurface[m_historyIndex ^ 1u]);
        data.newHistoryTexture = m_graph->getTextureIndex(m_history[m_historyIndex]);
        data.newSurfaceTexture = m_graph->getTextureIndex(m_historySurface[m_historyIndex]);

        return ScreenRays::write(commands, data);
    }
} //namespace vlx::engine
