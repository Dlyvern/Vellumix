#include "soft_sun_shadows.hpp"

#include "screen_rays.hpp"

#include "vellumix/graph/render_graph.hpp"

#include <cstddef>
#include <utility>

namespace vlx::engine
{
    std::unique_ptr<SoftSunShadows> SoftSunShadows::create()
    {
        gpu::GraphicsPipelineDesc trace = ScreenRays::makePipeline("soft_sun_trace", gpu::Format::R16Sfloat);
        gpu::GraphicsPipelineDesc blur = ScreenRays::makePipeline("soft_sun_blur", gpu::Format::R16Sfloat);

        if(trace.vertexShader.empty() || trace.fragmentShader.empty() || blur.fragmentShader.empty())
            return nullptr;

        auto shadows = std::unique_ptr<SoftSunShadows>(new SoftSunShadows());
        shadows->m_tracePipeline = std::move(trace);
        shadows->m_blurPipeline = std::move(blur);
        return shadows;
    }

    void SoftSunShadows::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_tracePipeline);
        device.preparePipeline(m_blurPipeline);
    }

    void SoftSunShadows::createTargets(graph::RenderGraph& graph, const ScreenRays& rays)
    {
        m_graph = &graph;
        m_rays = &rays;
        m_raw = graph.createTarget({"Soft sun shadows raw", m_tracePipeline.colorFormat, {1, 1}});
        m_result = graph.createTarget({"Soft sun shadows", m_blurPipeline.colorFormat, {1, 1}});
    }

    graph::TargetHandle SoftSunShadows::getResult() const
    {
        return m_result;
    }

    bool SoftSunShadows::render(gpu::CommandList& commands, const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection, uint64_t shadowData, SoftSunQuality quality) const
    {
        struct SoftSunPush
        {
            uint64_t data{0};
            uint64_t shadows{0};
            math::Vec3 cameraPosition{0.0f};
            uint32_t searchCount{0};
            uint32_t filterCount{0};
            uint32_t rawTexture{0};
        };

        static_assert(offsetof(SoftSunPush, cameraPosition) == 16 && offsetof(SoftSunPush, searchCount) == 28 && offsetof(SoftSunPush, rawTexture) == 36, "SoftSunPush must match the shader push block");

        constexpr uint32_t k_fewestSamples = 8;

        const graph::TargetHandle targets[]{m_raw, m_result};
        m_rays->resize(targets, m_rays->getExtent());

        SoftSunPush push;
        push.data = ScreenRays::write(commands, m_rays->makeCameraData(camera, jitter, sunDirection));
        push.shadows = shadowData;
        push.cameraPosition = camera.getPosition();
        push.searchCount = k_fewestSamples << static_cast<uint32_t>(quality);
        push.filterCount = push.searchCount * 2;
        push.rawTexture = m_graph->getTextureIndex(m_raw);

        return push.data != 0 && m_rays->draw(commands, {&m_raw, 1}, m_tracePipeline, &push, sizeof(push)) && m_rays->draw(commands, {&m_result, 1}, m_blurPipeline, &push, sizeof(push));
    }

    void SoftSunShadows::releaseTargets() const
    {
        const graph::TargetHandle targets[]{m_raw, m_result};
        m_rays->resize(targets, {1, 1});
    }
} //namespace vlx::engine
