#include "contact_shadows.hpp"

#include "screen_rays.hpp"

#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace vlx::engine
{
    std::unique_ptr<ContactShadows> ContactShadows::create()
    {
        gpu::GraphicsPipelineDesc trace = ScreenRays::makePipeline("contact_shadow_trace", gpu::Format::R8Unorm);
        gpu::GraphicsPipelineDesc blur = ScreenRays::makePipeline("contact_shadow_blur", gpu::Format::R8Unorm);

        if(trace.vertexShader.empty() || trace.fragmentShader.empty() || blur.fragmentShader.empty())
            return nullptr;

        auto shadows = std::unique_ptr<ContactShadows>(new ContactShadows());
        shadows->m_tracePipeline = std::move(trace);
        shadows->m_blurPipeline = std::move(blur);
        return shadows;
    }

    void ContactShadows::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_tracePipeline);
        device.preparePipeline(m_blurPipeline);
    }

    void ContactShadows::createTargets(graph::RenderGraph& graph, const ScreenRays& rays)
    {
        m_graph = &graph;
        m_rays = &rays;
        m_raw = graph.createTarget({"Contact shadows raw", m_tracePipeline.colorFormat, {1, 1}});
        m_result = graph.createTarget({"Contact shadows", m_blurPipeline.colorFormat, {1, 1}});
    }

    graph::TargetHandle ContactShadows::getResult() const
    {
        return m_result;
    }

    void ContactShadows::setSettings(const ContactShadowSettings& settings)
    {
        m_settings = settings;
        m_settings.length = std::clamp(settings.length, ContactShadowSettings::k_minLength, ContactShadowSettings::k_maxLength);
    }

    const ContactShadowSettings& ContactShadows::getSettings() const
    {
        return m_settings;
    }

    uint32_t ContactShadows::getStepCount() const
    {
        switch(m_settings.quality)
        {
            case ContactShadowQuality::Low: return 16;
            case ContactShadowQuality::Medium: return 32;
            case ContactShadowQuality::High: return 64;
        }

        return 64;
    }

    bool ContactShadows::render(gpu::CommandList& commands, const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection, uint64_t shadowData) const
    {
        struct ContactPush
        {
            uint64_t data{0};
            uint64_t shadows{0};
            math::Vec3 cameraPosition{0.0f};
            float reach{0.0f};
            uint32_t stepCount{0};
            uint32_t rawTexture{0};
        };

        static_assert(offsetof(ContactPush, cameraPosition) == 16 && offsetof(ContactPush, reach) == 28 && offsetof(ContactPush, rawTexture) == 36, "ContactPush must match the shader push block");

        const graph::TargetHandle targets[]{m_raw, m_result};
        m_rays->resize(targets, m_rays->getExtent());

        const ContactPush push{ScreenRays::write(commands, m_rays->makeCameraData(camera, jitter, sunDirection)), shadowData, camera.getPosition(), m_settings.length, getStepCount(), m_graph->getTextureIndex(m_raw)};

        return push.data != 0 && m_rays->draw(commands, {&m_raw, 1}, m_tracePipeline, &push, sizeof(push)) && m_rays->draw(commands, {&m_result, 1}, m_blurPipeline, &push, sizeof(push));
    }

    void ContactShadows::releaseTargets() const
    {
        const graph::TargetHandle targets[]{m_raw, m_result};
        m_rays->resize(targets, {1, 1});
    }
} //namespace vlx::engine
