#include "selection_outline.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <cstdint>
#include <optional>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        struct OutlinePushConstants
        {
            math::Vec4 color;
            uint32_t maskTexture;
            int32_t width;
        };
    } //namespace

    std::unique_ptr<SelectionOutline> SelectionOutline::create(gpu::Device& device, const engine::AssetStore& assets, const engine::SceneRenderer& renderer, gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc mask;
        mask.fragmentShader = gpu::loadShader("selection_mask.frag");
        mask.colorFormat = gpu::Format::R8Unorm;
        mask.depthTest = false;
        mask.depthWrite = false;

        auto drawer = EntityDrawer::create(assets, renderer, std::move(mask));

        gpu::GraphicsPipelineDesc outline;
        outline.vertexShader = gpu::loadShader("fullscreen.vert");
        outline.fragmentShader = gpu::loadShader("selection_outline.frag");

        if(!drawer || outline.vertexShader.empty() || outline.fragmentShader.empty())
            return nullptr;

        outline.colorFormat = colorFormat;
        outline.blendMode = gpu::BlendMode::Alpha;
        outline.depthTest = false;
        outline.depthWrite = false;

        drawer->preparePipelines(device);
        device.preparePipeline(outline);

        auto selectionOutline = std::unique_ptr<SelectionOutline>(new SelectionOutline());
        selectionOutline->m_drawer = std::move(drawer);
        selectionOutline->m_outlinePipeline = std::move(outline);
        return selectionOutline;
    }

    void SelectionOutline::addPasses(graph::RenderGraph& graph, graph::TargetHandle output)
    {
        m_mask = graph.createTarget({"Selection mask", gpu::Format::R8Unorm, {}, output});

        auto maskPass = std::make_unique<graph::RenderGraphPass>();
        maskPass->name = "Selection mask";
        maskPass->color = m_mask;
        maskPass->clear = gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f};
        maskPass->execute = [this](gpu::CommandList& commands)
        {
            m_hasMask = drawMask(commands);
        };

        graph.addPass(std::move(maskPass));

        auto outlinePass = std::make_unique<graph::RenderGraphPass>();
        outlinePass->name = "Selection outline";
        outlinePass->color = output;
        outlinePass->reads = {m_mask};
        outlinePass->execute = [this, &graph](gpu::CommandList& commands)
        {
            if(m_hasMask)
                drawOutline(commands, graph.getTextureIndex(m_mask));
        };

        graph.addPass(std::move(outlinePass));
    }

    void SelectionOutline::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    void SelectionOutline::setEntity(engine::Entity entity)
    {
        m_entity = entity;
    }

    bool SelectionOutline::drawMask(gpu::CommandList& commands)
    {
        const std::optional<EntityDrawer::Shape> shape = m_drawer->findShape(m_entity);

        if(!m_camera || !shape)
            return false;

        m_drawer->draw(commands, {m_camera->getProjectionMatrix() * m_camera->getViewMatrix(), m_camera->getPosition()}, *shape);
        return true;
    }

    void SelectionOutline::drawOutline(gpu::CommandList& commands, uint32_t maskTexture)
    {
        OutlinePushConstants push;
        push.color = m_color;
        push.maskTexture = maskTexture;
        push.width = m_width;

        commands.bindPipeline(m_outlinePipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
    }
} //namespace vlx::editor
