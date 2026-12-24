#include "engine/tonemapper.hpp"

#include "engine/shader_file.hpp"

#include "vellumix/graph/render_graph.hpp"

namespace vlx::engine
{
    namespace
    {
        struct PushConstants
        {
            uint32_t inputTexture;
            uint32_t curve;
        };
    } //namespace

    std::unique_ptr<Tonemapper> Tonemapper::create(gpu::Format outputFormat)
    {
        gpu::GraphicsPipelineDesc pipeline;
        pipeline.vertexShader = loadSpirv(VLX_SHADER_DIR "/fullscreen.vert.spv");
        pipeline.fragmentShader = loadSpirv(VLX_SHADER_DIR "/tonemap.frag.spv");

        if(pipeline.vertexShader.empty() || pipeline.fragmentShader.empty())
            return nullptr;

        pipeline.colorFormat = outputFormat;
        pipeline.depthTest = false;
        pipeline.depthWrite = false;

        auto tonemapper = std::unique_ptr<Tonemapper>(new Tonemapper());
        tonemapper->m_pipeline = std::move(pipeline);
        return tonemapper;
    }

    void Tonemapper::addPasses(graph::RenderGraph& graph, graph::TargetHandle input, graph::TargetHandle output)
    {
        m_input = input;

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Tonemap";
        pass->color = output;
        pass->reads = {input};
        pass->execute = [this, &graph](gpu::CommandList& commands)
        {
            draw(commands, graph.getTextureIndex(m_input));
        };

        graph.addPass(std::move(pass));
    }

    void Tonemapper::setCurve(TonemapCurve curve)
    {
        m_curve = curve;
    }

    TonemapCurve Tonemapper::getCurve() const
    {
        return m_curve;
    }

    void Tonemapper::draw(gpu::CommandList& commands, uint32_t inputTexture)
    {
        PushConstants push;
        push.inputTexture = inputTexture;
        push.curve = static_cast<uint32_t>(m_curve);

        commands.bindPipeline(m_pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
    }
} //namespace vlx::engine
