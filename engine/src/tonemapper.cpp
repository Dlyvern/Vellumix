#include "engine/tonemapper.hpp"

#include "color_grading.hpp"
#include "local_exposure.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstring>
#include <optional>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        struct PushConstants
        {
            uint32_t inputTexture{0};
            uint32_t curve{0};
            uint32_t writeLuma{0};
            uint32_t padding{0};
            LocalExposure::GpuData localExposure;
            uint64_t colorGrading{0};
        };

        static_assert(offsetof(PushConstants, localExposure) == 16);
        static_assert(offsetof(PushConstants, colorGrading) == 48);
        static_assert(sizeof(PushConstants) == 56);

        struct StretchConstants
        {
            math::Vec2 pixelSize{0.0f};
            uint32_t inputTexture{0};
        };
    } //namespace

    std::unique_ptr<Tonemapper> Tonemapper::create(gpu::Format outputFormat)
    {
        gpu::GraphicsPipelineDesc pipeline;
        pipeline.vertexShader = gpu::loadShader("fullscreen.vert");
        pipeline.fragmentShader = gpu::loadShader("tonemap.frag");

        pipeline.colorFormat = outputFormat;
        pipeline.depthTest = false;
        pipeline.depthWrite = false;

        gpu::GraphicsPipelineDesc fxaa = pipeline;
        fxaa.fragmentShader = gpu::loadShader("fxaa.frag");

        gpu::GraphicsPipelineDesc stretch = pipeline;
        stretch.fragmentShader = gpu::loadShader("stretch.frag");

        if(pipeline.vertexShader.empty() || pipeline.fragmentShader.empty() || fxaa.fragmentShader.empty() || stretch.fragmentShader.empty())
            return nullptr;

        auto tonemapper = std::unique_ptr<Tonemapper>(new Tonemapper());
        tonemapper->m_pipeline = std::move(pipeline);
        tonemapper->m_fxaaPipeline = std::move(fxaa);
        tonemapper->m_stretchPipeline = std::move(stretch);
        return tonemapper;
    }

    void Tonemapper::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::GraphicsPipelineDesc* pipeline : {&m_pipeline, &m_fxaaPipeline, &m_stretchPipeline})
            device.preparePipeline(*pipeline);
    }

    void Tonemapper::addPasses(graph::RenderGraph& graph, graph::TargetHandle input, graph::TargetHandle output)
    {
        m_graph = &graph;
        m_input = input;
        m_output = output;
        m_fxaaInput = graph.createTarget({"FXAA input", m_pipeline.colorFormat, {1, 1}});
        m_stretchInput = graph.createTarget({"Stretch input", m_pipeline.colorFormat, {1, 1}});

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Tonemap";
        pass->reads = {input};
        pass->execute = [this](gpu::CommandList& commands) { render(commands); };
        graph.addPass(std::move(pass));
    }

    void Tonemapper::setInput(graph::TargetHandle input)
    {
        m_input = input;
    }

    graph::TargetHandle Tonemapper::getInput() const
    {
        return m_input;
    }

    void Tonemapper::setCurve(TonemapCurve curve)
    {
        m_curve = curve;
    }

    TonemapCurve Tonemapper::getCurve() const
    {
        return m_curve;
    }

    void Tonemapper::setFxaa(bool enabled)
    {
        m_fxaa = enabled;
    }

    bool Tonemapper::isFxaa() const
    {
        return m_fxaa;
    }

    void Tonemapper::setLocalExposure(const LocalExposure* localExposure)
    {
        m_localExposure = localExposure;
    }

    void Tonemapper::setColorGrading(const ColorGradingSettings& settings)
    {
        m_colorGrading = settings;
    }

    void Tonemapper::render(gpu::CommandList& commands)
    {
        constexpr gpu::Extent2D k_unused{1, 1};

        const gpu::Extent2D full = m_graph->getExtent(m_output);
        const gpu::Extent2D size = m_graph->getExtent(m_input);

        if(full.width == 0 || full.height == 0 || size.width == 0 || size.height == 0)
            return;

        const bool stretches = size.width != full.width || size.height != full.height;
        const graph::TargetHandle picture = stretches ? m_stretchInput : m_output;

        m_graph->resizeTarget(m_fxaaInput, m_fxaa ? size : k_unused);
        m_graph->resizeTarget(m_stretchInput, stretches ? size : k_unused);

        PushConstants push;
        push.inputTexture = m_graph->getTextureIndex(m_input);
        push.curve = static_cast<uint32_t>(m_curve);
        push.writeLuma = m_fxaa ? 1u : 0u;
        push.colorGrading = writeColorGrading(commands);

        if(m_localExposure)
            push.localExposure = m_localExposure->describe();

        if(!draw(commands, m_fxaa ? m_fxaaInput : picture, m_pipeline, &push, sizeof(push)))
            return;

        if(m_fxaa)
        {
            gpu::GpuZone zone(commands, "FXAA");
            const uint32_t fxaaInput = m_graph->getTextureIndex(m_fxaaInput);

            commands.transition(m_graph->getTexture(m_fxaaInput), gpu::TextureState::Sampled);
            draw(commands, picture, m_fxaaPipeline, &fxaaInput, sizeof(fxaaInput));
        }

        if(stretches)
        {
            gpu::GpuZone zone(commands, "Stretch");

            StretchConstants stretch;
            stretch.pixelSize = {1.0f / static_cast<float>(full.width), 1.0f / static_cast<float>(full.height)};
            stretch.inputTexture = m_graph->getTextureIndex(m_stretchInput);

            commands.transition(m_graph->getTexture(m_stretchInput), gpu::TextureState::Sampled);
            draw(commands, m_output, m_stretchPipeline, &stretch, sizeof(stretch));
        }
    }

    uint64_t Tonemapper::writeColorGrading(gpu::CommandList& commands) const
    {
        if(!m_colorGrading.changesPicture())
            return 0;

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(ColorGrading), 16);

        if(!memory.valid())
            return 0;

        const ColorGrading grading = ColorGrading::make(m_colorGrading);
        std::memcpy(memory.data, &grading, sizeof(grading));
        return memory.deviceAddress;
    }

    bool Tonemapper::draw(gpu::CommandList& commands, graph::TargetHandle target, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const
    {
        const gpu::TextureHandle texture = m_graph->getTexture(target);

        if(!texture.valid() || !commands.beginRendering(texture, std::nullopt))
            return false;

        commands.bindPipeline(pipeline);
        commands.pushConstants(push, pushSize);
        commands.draw(3);
        commands.endRendering();

        return true;
    }
} //namespace vlx::engine
