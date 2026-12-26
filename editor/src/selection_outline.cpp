#include "selection_outline.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <cstddef>
#include <cstdint>

namespace vlx::editor
{
    namespace
    {
        constexpr uint32_t k_noTexture = 0xFFFFFFFFu;
        constexpr uint32_t k_alphaMaskConstant = 0;

        struct MaskPushConstants
        {
            math::Mat4 modelViewProjection;
            uint32_t baseColorTexture;
            float alphaCutoff;
        };

        struct OutlinePushConstants
        {
            math::Vec4 color;
            uint32_t maskTexture;
            int32_t width;
        };
    } //namespace

    std::unique_ptr<SelectionOutline> SelectionOutline::create(engine::AssetStore& assets, gpu::Format colorFormat)
    {
        using Vertex = engine::assets::MeshVertex;

        gpu::GraphicsPipelineDesc opaqueMask;
        opaqueMask.vertexShader = gpu::loadSpirv(VLX_SHADER_DIR "/selection_mask.vert.spv");
        opaqueMask.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/selection_mask.frag.spv");

        gpu::GraphicsPipelineDesc outline;
        outline.vertexShader = gpu::loadSpirv(VLX_SHADER_DIR "/fullscreen.vert.spv");
        outline.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/selection_outline.frag.spv");

        if(opaqueMask.vertexShader.empty() || opaqueMask.fragmentShader.empty() || outline.vertexShader.empty() || outline.fragmentShader.empty())
            return nullptr;

        opaqueMask.colorFormat = gpu::Format::R8Unorm;
        opaqueMask.cullMode = gpu::CullMode::Back;
        opaqueMask.depthTest = false;
        opaqueMask.depthWrite = false;
        opaqueMask.vertexStride = sizeof(Vertex);
        opaqueMask.vertexAttributes =
        {
            {0, gpu::VertexFormat::Float3, offsetof(Vertex, position)},
            {2, gpu::VertexFormat::Float2, offsetof(Vertex, uv)},
        };

        gpu::GraphicsPipelineDesc alphaMask = opaqueMask;
        alphaMask.constants = {{k_alphaMaskConstant, 1}};

        outline.colorFormat = colorFormat;
        outline.blendMode = gpu::BlendMode::Alpha;
        outline.depthTest = false;
        outline.depthWrite = false;

        auto selectionOutline = std::unique_ptr<SelectionOutline>(new SelectionOutline(assets));
        selectionOutline->m_opaqueMaskPipeline = std::move(opaqueMask);
        selectionOutline->m_alphaMaskPipeline = std::move(alphaMask);
        selectionOutline->m_outlinePipeline = std::move(outline);
        return selectionOutline;
    }

    SelectionOutline::SelectionOutline(engine::AssetStore& assets) : m_assets(assets)
    {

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
        if(!m_camera || !m_entity.isValid())
            return false;

        const engine::components::StaticMesh* staticMesh = m_entity.get<engine::components::StaticMesh>();

        if(!staticMesh)
            return false;

        const engine::Mesh* mesh = m_assets.get(staticMesh->mesh);

        if(!mesh)
            return false;

        const math::Mat4 model = m_entity.getWorldMatrix();

        MaskPushConstants push;
        push.modelViewProjection = m_camera->getProjectionMatrix() * m_camera->getViewMatrix() * model;

        if(math::isMirrored(model))
            commands.setFrontFace(gpu::FrontFace::Clockwise);

        int boundPipeline = -1;

        for(const engine::MeshSection& section : mesh->sections)
        {
            const engine::Material* material = m_assets.get(section.material);
            const bool isMasked = material && material->alphaMode == engine::assets::AlphaMode::Mask;
            const int pipeline = isMasked ? 1 : 0;

            if(pipeline != boundPipeline)
            {
                commands.bindPipeline(isMasked ? m_alphaMaskPipeline : m_opaqueMaskPipeline);
                mesh->geometry->bind(commands);
                boundPipeline = pipeline;
            }

            commands.setCullMode(material && material->doubleSided ? gpu::CullMode::None : gpu::CullMode::Back);

            const gpu::Texture* baseColor = isMasked ? m_assets.get(material->baseColor) : nullptr;

            push.baseColorTexture = baseColor ? baseColor->getIndex() : k_noTexture;
            push.alphaCutoff = material ? material->alphaCutoff : 0.5f;

            commands.pushConstants(&push, sizeof(push));
            commands.drawIndexed(section.indexCount, section.firstIndex, static_cast<int32_t>(mesh->firstVertex));
        }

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
