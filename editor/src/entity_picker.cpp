#include "entity_picker.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/frustum.hpp"

#include <cstddef>
#include <cstdint>

namespace vlx::editor
{
    namespace
    {
        constexpr uint32_t k_noTexture = 0xFFFFFFFFu;
        constexpr uint32_t k_alphaMaskConstant = 0;

        struct PushConstants
        {
            math::Mat4 modelViewProjection;
            uint32_t baseColorTexture;
            float alphaCutoff;
            uint32_t entityValue;
        };

        math::Mat4 makePickMatrix(uint32_t x, uint32_t y, gpu::Extent2D extent)
        {
            const float width = static_cast<float>(extent.width);
            const float height = static_cast<float>(extent.height);
            const float centerX = 2.0f * (static_cast<float>(x) + 0.5f) / width - 1.0f;
            const float centerY = 2.0f * (static_cast<float>(y) + 0.5f) / height - 1.0f;

            math::Mat4 pick(1.0f);
            pick[0][0] = width;
            pick[1][1] = height;
            pick[3][0] = -width * centerX;
            pick[3][1] = -height * centerY;
            return pick;
        }
    } //namespace

    std::unique_ptr<EntityPicker> EntityPicker::create(gpu::Device& device, engine::AssetStore& assets)
    {
        using Vertex = engine::assets::MeshVertex;

        gpu::GraphicsPipelineDesc opaque;
        opaque.vertexShader = gpu::loadSpirv(VLX_SHADER_DIR "/selection_mask.vert.spv");
        opaque.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/entity_id.frag.spv");

        if(opaque.vertexShader.empty() || opaque.fragmentShader.empty())
            return nullptr;

        opaque.colorFormat = gpu::Format::R32Uint;
        opaque.depthFormat = graph::RenderGraph::k_depthFormat;
        opaque.cullMode = gpu::CullMode::Back;
        opaque.vertexStride = sizeof(Vertex);
        opaque.vertexAttributes =
        {
            {0, gpu::VertexFormat::Float3, offsetof(Vertex, position)},
            {2, gpu::VertexFormat::Float2, offsetof(Vertex, uv)},
        };

        gpu::GraphicsPipelineDesc masked = opaque;
        masked.constants = {{k_alphaMaskConstant, 1}};

        auto readback = gpu::Buffer::create(device, {gpu::BufferUsage::Readback, nullptr, sizeof(uint32_t)});

        if(!readback)
            return nullptr;

        auto picker = std::unique_ptr<EntityPicker>(new EntityPicker(assets));
        picker->m_opaquePipeline = std::move(opaque);
        picker->m_maskedPipeline = std::move(masked);
        picker->m_readback = std::move(readback);
        return picker;
    }

    EntityPicker::EntityPicker(engine::AssetStore& assets) : m_assets(assets)
    {

    }

    void EntityPicker::addPasses(graph::RenderGraph& graph, graph::TargetHandle viewport)
    {
        m_ids = graph.createTarget({"Entity ID", gpu::Format::R32Uint, {1, 1}});
        m_depth = graph.createTarget({"Entity ID depth", graph::RenderGraph::k_depthFormat, {1, 1}});

        auto idPass = std::make_unique<graph::RenderGraphPass>();
        idPass->name = "Entity ID";
        idPass->color = m_ids;
        idPass->depth = m_depth;
        idPass->clear = gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f};
        idPass->execute = [this, &graph, viewport](gpu::CommandList& commands)
        {
            ++m_frame;
            collectResult();
            m_copyThisFrame = drawIds(commands, graph.getExtent(viewport));
        };

        graph.addPass(std::move(idPass));

        auto readbackPass = std::make_unique<graph::RenderGraphPass>();
        readbackPass->name = "Entity ID readback";
        readbackPass->execute = [this, &graph](gpu::CommandList& commands)
        {
            if(m_copyThisFrame)
                commands.copyToBuffer(graph.getTexture(m_ids), *m_readback);
        };

        graph.addPass(std::move(readbackPass));
    }

    void EntityPicker::setScene(engine::Scene* scene)
    {
        m_scene = scene;
        m_drawnScene = nullptr;
        m_drawnEntities.clear();
        m_request.reset();
        m_result.reset();
        m_inFlight = false;
    }

    void EntityPicker::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    void EntityPicker::requestPick(uint32_t x, uint32_t y)
    {
        m_request = Request{x, y};
    }

    std::optional<engine::Entity> EntityPicker::takeResult()
    {
        std::optional<engine::Entity> result = m_result;
        m_result.reset();
        return result;
    }

    void EntityPicker::collectResult()
    {
        if(!m_inFlight || m_frame < m_drawnFrame + gpu::CommandQueue::k_framesInFlight)
            return;

        m_inFlight = false;

        const void* mapped = m_readback->getMappedData();

        if(!mapped)
        {
            VLX_ERROR("Entity picker readback buffer is not mapped");
            return;
        }

        const uint32_t value = *static_cast<const uint32_t*>(mapped);

        engine::Entity picked;

        if(value > 0 && value <= m_drawnEntities.size())
        {
            const engine::Entity candidate(m_drawnScene, m_drawnEntities[value - 1]);

            if(candidate.isValid())
                picked = candidate;
        }

        m_result = picked;
    }

    bool EntityPicker::drawIds(gpu::CommandList& commands, gpu::Extent2D viewportExtent)
    {
        if(!m_request || m_inFlight || !m_scene || !m_camera)
            return false;

        const Request request = *m_request;
        m_request.reset();

        if(request.x >= viewportExtent.width || request.y >= viewportExtent.height)
            return false;

        const math::Mat4 viewProjection = makePickMatrix(request.x, request.y, viewportExtent) * m_camera->getProjectionMatrix() * m_camera->getViewMatrix();
        const math::Frustum frustum = math::makeFrustum(viewProjection);

        m_drawnEntities.clear();
        m_drawnScene = m_scene;

        const engine::Mesh* boundMesh = nullptr;
        int boundPipeline = -1;
        bool boundMirrored = false;

        m_scene->each<engine::components::StaticMesh>([&](engine::Entity entity, engine::components::StaticMesh& staticMesh)
        {
            const engine::Mesh* mesh = m_assets.get(staticMesh.mesh);

            if(!mesh)
                return;

            const math::Mat4 model = entity.getWorldMatrix();

            if(!math::intersects(frustum, math::transform(mesh->bounds, model)))
                return;

            m_drawnEntities.push_back(entity.getId());

            const bool isMirrored = math::isMirrored(model);

            if(isMirrored != boundMirrored)
            {
                commands.setFrontFace(isMirrored ? gpu::FrontFace::Clockwise : gpu::FrontFace::CounterClockwise);
                boundMirrored = isMirrored;
            }

            PushConstants push;
            push.modelViewProjection = viewProjection * model;
            push.entityValue = static_cast<uint32_t>(m_drawnEntities.size());

            for(const engine::MeshSection& section : mesh->sections)
            {
                const engine::Material* material = m_assets.get(section.material);
                const bool isMasked = material && material->alphaMode == engine::assets::AlphaMode::Mask;
                const int pipeline = isMasked ? 1 : 0;

                if(pipeline != boundPipeline)
                {
                    commands.bindPipeline(isMasked ? m_maskedPipeline : m_opaquePipeline);
                    boundPipeline = pipeline;
                    boundMesh = nullptr;
                }

                if(mesh != boundMesh)
                {
                    mesh->geometry->bind(commands);
                    boundMesh = mesh;
                }

                commands.setCullMode(material && material->doubleSided ? gpu::CullMode::None : gpu::CullMode::Back);

                const gpu::Texture* baseColor = isMasked ? m_assets.get(material->baseColor) : nullptr;

                push.baseColorTexture = baseColor ? baseColor->getIndex() : k_noTexture;
                push.alphaCutoff = material ? material->alphaCutoff : 0.5f;

                commands.pushConstants(&push, sizeof(push));
                commands.drawIndexed(section.indexCount, section.firstIndex, static_cast<int32_t>(mesh->firstVertex));
            }
        });

        m_inFlight = true;
        m_drawnFrame = m_frame;
        return true;
    }
} //namespace vlx::editor
