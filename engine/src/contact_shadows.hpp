#ifndef VLX_ENGINE_CONTACT_SHADOWS_HPP
#define VLX_ENGINE_CONTACT_SHADOWS_HPP

#include "engine/camera.hpp"
#include "engine/contact_shadow_settings.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class ScreenRays;

    class ContactShadows
    {
    public:
        static std::unique_ptr<ContactShadows> create();
        void preparePipelines(gpu::Device& device) const;

        void createTargets(graph::RenderGraph& graph, const ScreenRays& rays);
        graph::TargetHandle getResult() const;

        void setSettings(const ContactShadowSettings& settings);
        const ContactShadowSettings& getSettings() const;

        [[nodiscard]] bool render(gpu::CommandList& commands, const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection, uint64_t shadowData) const;
        void releaseTargets() const;

    private:
        ContactShadows() = default;

        uint32_t getStepCount() const;

        graph::RenderGraph* m_graph{nullptr};
        const ScreenRays* m_rays{nullptr};
        graph::TargetHandle m_raw;
        graph::TargetHandle m_result;

        gpu::GraphicsPipelineDesc m_tracePipeline;
        gpu::GraphicsPipelineDesc m_blurPipeline;

        ContactShadowSettings m_settings;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_CONTACT_SHADOWS_HPP
