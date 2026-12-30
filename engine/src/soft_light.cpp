#include "soft_light.hpp"

#include "draw_list.hpp"
#include "scene_surface.hpp"
#include "screen_rays.hpp"

#include "vellumix/graph/render_graph.hpp"

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace vlx::engine
{
    std::unique_ptr<SoftLight> SoftLight::create(gpu::Format colorFormat)
    {
        constexpr std::array<const char*, 4> k_shaders{"soft_light", "soft_light_reflection", "soft_light_radiance", "soft_light_both"};
        constexpr std::array<size_t, 4> k_savedPictures{0, 1, 1, 2};

        auto light = std::unique_ptr<SoftLight>(new SoftLight());

        for(size_t i = 0; i < k_shaders.size(); ++i)
        {
            gpu::GraphicsPipelineDesc pipeline = ScreenRays::makePipeline(k_shaders[i], colorFormat);
            pipeline.extraColorFormats.assign(k_savedPictures[i], k_savedFormat);
            pipeline.blendMode = gpu::BlendMode::Premultiplied;

            if(pipeline.vertexShader.empty() || pipeline.fragmentShader.empty())
                return nullptr;

            light->m_subsurfacePipelines[i] = pipeline;
            light->m_subsurfacePipelines[i].constants = {{k_subsurfaceConstant, 1}};
            light->m_pipelines[i] = std::move(pipeline);
        }

        return light;
    }

    void SoftLight::preparePipelines(gpu::Device& device) const
    {
        for(const Pipelines* pipelines : {&m_pipelines, &m_subsurfacePipelines})
        {
            for(const gpu::GraphicsPipelineDesc& pipeline : *pipelines)
                device.preparePipeline(pipeline);
        }
    }

    void SoftLight::connect(graph::RenderGraph& graph, const SceneSurface& surface, graph::TargetHandle color)
    {
        m_graph = &graph;
        m_surface = &surface;
        m_color = color;
    }

    void SoftLight::render(gpu::CommandList& commands, const View& view) const
    {
        struct SoftLightPush
        {
            uint64_t rays{0};
            uint64_t scene{0};
            uint32_t smoothNormalTexture{0};
            uint32_t subsurfaceTexture{0};
        };

        static_assert(offsetof(SoftLightPush, scene) == 8 && offsetof(SoftLightPush, smoothNormalTexture) == 16 && offsetof(SoftLightPush, subsurfaceTexture) == 20, "SoftLightPush must match the shader push block");

        const gpu::TextureHandle color = m_graph->getTexture(m_color);

        if(view.rays == 0 || view.scene == 0 || !color.valid())
            return;

        std::vector<gpu::ColorAttachment> colors{{color, std::nullopt}};

        for(const graph::TargetHandle saved : {view.savedReflection, view.savedLight})
        {
            if(saved.valid())
                colors.push_back({m_graph->getTexture(saved), gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f}});
        }

        if(!commands.beginRendering(colors))
            return;

        const Pipelines& pipelines = m_surface->hasSubsurface() ? m_subsurfacePipelines : m_pipelines;
        const size_t saves = (view.savedReflection.valid() ? 1 : 0) + (view.savedLight.valid() ? 2 : 0);
        const SoftLightPush push{view.rays, view.scene, m_surface->getSmoothNormalTexture(), m_surface->getSubsurfaceTexture()};

        commands.bindPipeline(pipelines[saves]);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
        commands.endRendering();
    }
} //namespace vlx::engine
