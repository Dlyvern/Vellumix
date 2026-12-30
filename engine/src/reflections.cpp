#include "reflections.hpp"

#include "screen_rays.hpp"
#include "soft_light.hpp"

#include "vellumix/graph/render_graph.hpp"

#include <utility>

namespace vlx::engine
{
    std::unique_ptr<Reflections> Reflections::create(gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc trace = ScreenRays::makePipeline("reflection_trace", gpu::Format::RGBA16Sfloat);
        trace.extraColorFormats = {gpu::Format::RGBA16Sfloat};

        gpu::GraphicsPipelineDesc resolve = ScreenRays::makePipeline("reflection_resolve", gpu::Format::RGBA16Sfloat);
        resolve.extraColorFormats = {gpu::Format::R16Sfloat};

        gpu::GraphicsPipelineDesc blend = ScreenRays::makePipeline("reflection_blend", gpu::Format::RGBA16Sfloat);
        blend.extraColorFormats = {gpu::Format::RG16Sfloat};

        gpu::GraphicsPipelineDesc blur = ScreenRays::makePipeline("reflection_blur", gpu::Format::RGBA16Sfloat);
        gpu::GraphicsPipelineDesc view = ScreenRays::makePipeline("reflection_view", colorFormat);

        gpu::GraphicsPipelineDesc apply = ScreenRays::makePipeline("reflection_apply", colorFormat);
        apply.blendMode = gpu::BlendMode::Premultiplied;

        for(const gpu::GraphicsPipelineDesc* pipeline : {&trace, &resolve, &blend, &blur, &apply, &view})
        {
            if(pipeline->vertexShader.empty() || pipeline->fragmentShader.empty())
                return nullptr;
        }

        auto reflections = std::unique_ptr<Reflections>(new Reflections());
        reflections->m_tracePipeline = std::move(trace);
        reflections->m_resolvePipeline = std::move(resolve);
        reflections->m_blendPipeline = std::move(blend);
        reflections->m_blurPipeline = std::move(blur);
        reflections->m_applyPipeline = std::move(apply);
        reflections->m_viewPipeline = std::move(view);
        return reflections;
    }

    void Reflections::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::GraphicsPipelineDesc* pipeline : {&m_tracePipeline, &m_resolvePipeline, &m_blendPipeline, &m_blurPipeline, &m_applyPipeline, &m_viewPipeline})
            device.preparePipeline(*pipeline);
    }

    void Reflections::createTargets(graph::RenderGraph& graph, const ScreenRays& rays)
    {
        m_graph = &graph;
        m_rays = &rays;
        m_softReflection = graph.createTarget({"Soft reflection", SoftLight::k_savedFormat, {1, 1}});
        m_hit = graph.createTarget({"Reflection hit", m_tracePipeline.colorFormat, {1, 1}});
        m_ray = graph.createTarget({"Reflection ray", m_tracePipeline.extraColorFormats[0], {1, 1}});
        m_reflected = graph.createTarget({"Reflected color", m_resolvePipeline.colorFormat, {1, 1}});
        m_length = graph.createTarget({"Reflection length", m_resolvePipeline.extraColorFormats[0], {1, 1}});

        for(graph::TargetHandle& history : m_history)
            history = graph.createTarget({"Reflection history", m_blendPipeline.colorFormat, {1, 1}});

        for(graph::TargetHandle& surface : m_historySurface)
            surface = graph.createTarget({"Reflection history surface", m_blendPipeline.extraColorFormats[0], {1, 1}});
    }

    graph::TargetHandle Reflections::getSoftReflection() const
    {
        return m_softReflection;
    }

    std::vector<graph::TargetHandle> Reflections::getRayTargets() const
    {
        return {m_hit, m_ray};
    }

    std::vector<graph::TargetHandle> Reflections::getWorkTargets() const
    {
        return {m_reflected, m_length, m_history[0], m_history[1], m_historySurface[0], m_historySurface[1]};
    }

    uint32_t Reflections::getRayStep() const
    {
        return m_settings.quality == ReflectionQuality::High ? 1 : 2;
    }

    uint32_t Reflections::getWorkStep() const
    {
        return m_settings.quality == ReflectionQuality::Low ? 2 : 1;
    }

    bool Reflections::prepareTargets()
    {
        const gpu::Extent2D full = m_rays->getExtent();
        const gpu::Extent2D work = ScreenRays::shrink(full, getWorkStep());
        const gpu::Extent2D old = m_graph->getExtent(m_history[0]);

        if(old.width != work.width || old.height != work.height)
            resetHistory();

        m_graph->resizeTarget(m_softReflection, full);
        m_rays->resize(getRayTargets(), ScreenRays::shrink(full, getRayStep()));
        m_rays->resize(getWorkTargets(), work);

        return m_graph->getTexture(m_softReflection).valid();
    }

    void Reflections::releaseTargets()
    {
        constexpr gpu::Extent2D k_unused{1, 1};

        m_graph->resizeTarget(m_softReflection, k_unused);
        m_rays->resize(getRayTargets(), k_unused);
        m_rays->resize(getWorkTargets(), k_unused);
        resetHistory();
    }

    void Reflections::resetHistory()
    {
        m_hasHistory = false;
    }

    void Reflections::setSettings(const ReflectionSettings& settings)
    {
        m_settings = settings;
    }

    const ReflectionSettings& Reflections::getSettings() const
    {
        return m_settings;
    }

    uint64_t Reflections::render(gpu::CommandList& commands, uint64_t fogData)
    {
        const uint64_t data = writeData(commands);

        m_hasHistory = data != 0 && drawPasses(commands, data, fogData);

        if(!m_hasHistory)
            return 0;

        m_historyIndex ^= 1u;
        return data;
    }

    bool Reflections::drawPasses(gpu::CommandList& commands, uint64_t data, uint64_t fogData) const
    {
        struct ResolvePush
        {
            uint64_t reflection{0};
            uint64_t fog{0};
            uint32_t hasFog{0};
            uint32_t padding{0};
        };

        const ResolvePush resolve{.reflection = data, .fog = fogData, .hasFog = fogData != 0 ? 1u : 0u};
        const graph::TargetHandle resolved[]{m_reflected, m_length};
        const graph::TargetHandle blended[]{m_history[m_historyIndex], m_historySurface[m_historyIndex]};

        return m_rays->draw(commands, getRayTargets(), m_tracePipeline, &data, sizeof(data))
            && m_rays->draw(commands, resolved, m_resolvePipeline, &resolve, sizeof(resolve))
            && m_rays->draw(commands, blended, m_blendPipeline, &data, sizeof(data))
            && m_rays->draw(commands, {&m_reflected, 1}, m_blurPipeline, &data, sizeof(data));
    }

    void Reflections::apply(gpu::CommandList& commands, uint64_t data, uint32_t hazeTexture) const
    {
        struct ApplyPush
        {
            uint64_t reflection{0};
            uint32_t softReflectionTexture{0};
            uint32_t hazeTexture{0};
        };

        const ApplyPush push{data, m_graph->getTextureIndex(m_softReflection), hazeTexture};
        m_rays->drawOnColor(commands, m_applyPipeline, &push, sizeof(push));
    }

    void Reflections::renderView(gpu::CommandList& commands, uint64_t data, bool raysOnly) const
    {
        struct ViewPush
        {
            uint64_t reflection{0};
            uint32_t softReflectionTexture{0};
            uint32_t raysOnly{0};
        };

        const ViewPush push{data, m_graph->getTextureIndex(m_softReflection), raysOnly ? 1u : 0u};
        m_rays->drawOnColor(commands, m_viewPipeline, &push, sizeof(push));
    }

    uint64_t Reflections::writeData(gpu::CommandList& commands) const
    {
        ScreenRays::Data data = m_rays->makeData(getRayStep(), getWorkStep(), m_hasHistory);
        data.maxRoughness = m_settings.roughnessLimit;
        data.hitTexture = m_graph->getTextureIndex(m_hit);
        data.rayTexture = m_graph->getTextureIndex(m_ray);
        data.resultTexture = m_graph->getTextureIndex(m_reflected);
        data.lengthTexture = m_graph->getTextureIndex(m_length);
        data.oldHistoryTexture = m_graph->getTextureIndex(m_history[m_historyIndex ^ 1u]);
        data.oldSurfaceTexture = m_graph->getTextureIndex(m_historySurface[m_historyIndex ^ 1u]);
        data.newHistoryTexture = m_graph->getTextureIndex(m_history[m_historyIndex]);
        data.newSurfaceTexture = m_graph->getTextureIndex(m_historySurface[m_historyIndex]);

        return ScreenRays::write(commands, data);
    }
} //namespace vlx::engine
