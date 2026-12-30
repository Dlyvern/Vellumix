#include "entity_drawer.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/gpu/shader_file.hpp"

#include <cstddef>
#include <utility>

namespace vlx::editor
{
    std::unique_ptr<EntityDrawer> EntityDrawer::create(const engine::AssetStore& assets, const engine::SceneRenderer& renderer, gpu::GraphicsPipelineDesc pipeline)
    {
        using Vertex = engine::assets::PackedVertex;

        constexpr uint32_t k_alphaMaskConstant = 0;
        constexpr uint32_t k_swayConstant = 2;

        pipeline.vertexShader = gpu::loadShader("selection_mask.vert");

        if(pipeline.vertexShader.empty() || pipeline.fragmentShader.empty())
            return nullptr;

        pipeline.cullMode = gpu::CullMode::Back;
        pipeline.vertexStride = sizeof(Vertex);
        pipeline.vertexAttributes =
        {
            {0, gpu::VertexFormat::UInt3, offsetof(Vertex, positionAndNormal)},
            {1, gpu::VertexFormat::Float2, offsetof(Vertex, uv)},
        };

        auto drawer = std::unique_ptr<EntityDrawer>(new EntityDrawer(assets, renderer));

        for(const bool isMasked : {false, true})
        {
            for(const bool isMoving : {false, true})
            {
                pipeline.constants = {{k_alphaMaskConstant, isMasked}, {k_swayConstant, isMoving}};
                drawer->getPipeline(isMasked, isMoving) = pipeline;
            }
        }

        return drawer;
    }

    EntityDrawer::EntityDrawer(const engine::AssetStore& assets, const engine::SceneRenderer& renderer) : m_assets(assets), m_renderer(renderer)
    {

    }

    void EntityDrawer::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::GraphicsPipelineDesc& pipeline : m_pipelines)
            device.preparePipeline(pipeline);
    }

    std::optional<EntityDrawer::Shape> EntityDrawer::findShape(engine::Entity entity) const
    {
        const auto* staticMesh = entity.isValid() ? entity.get<engine::components::StaticMesh>() : nullptr;
        const engine::Mesh* mesh = staticMesh ? m_assets.get(staticMesh->mesh) : nullptr;

        if(!mesh)
            return std::nullopt;

        Shape shape;
        shape.mesh = mesh;
        shape.ownMaterials = entity.get<engine::components::OwnMaterials>();
        shape.model = entity.getWorldMatrix();
        shape.plant = m_renderer.findMovingPlant(entity);
        shape.bounds = shape.plant ? shape.plant->bounds : math::transform(mesh->bounds, shape.model);
        return shape;
    }

    void EntityDrawer::draw(gpu::CommandList& commands, const math::Mat4& viewProjection, const Shape& shape, uint32_t entityValue)
    {
        struct PushConstants
        {
            math::Mat4 matrix;
            uint32_t baseColorTexture;
            float alphaCutoff;
            uint32_t entityValue;
            float flutter;
            uint64_t objects;
            uint64_t wind;
            uint32_t object;
            uint32_t padding;
            math::Vec2 repeat;
        };

        static_assert(offsetof(PushConstants, objects) == 80 && offsetof(PushConstants, object) == 96 && offsetof(PushConstants, repeat) == 104, "PushConstants must match selection_mask.vert");

        const engine::Mesh& mesh = *shape.mesh;

        PushConstants push{};
        push.matrix = shape.plant ? viewProjection : viewProjection * shape.model * mesh.grid.toMatrix();
        push.entityValue = entityValue;

        if(shape.plant)
        {
            push.objects = shape.plant->objects;
            push.object = shape.plant->object;
            push.wind = shape.plant->wind;
        }

        commands.setFrontFace(math::isMirrored(shape.model) ? gpu::FrontFace::Clockwise : gpu::FrontFace::CounterClockwise);

        const gpu::GraphicsPipelineDesc* boundPipeline = nullptr;

        for(const engine::MeshSection& section : mesh.sections)
        {
            const engine::Material* material = m_assets.get(shape.ownMaterials ? shape.ownMaterials->replace(section.material, m_assets) : section.material);
            const bool isMasked = material && material->alphaMode == engine::assets::AlphaMode::Mask;
            const gpu::GraphicsPipelineDesc& pipeline = getPipeline(isMasked, shape.plant.has_value());

            if(&pipeline != std::exchange(boundPipeline, &pipeline))
            {
                commands.bindPipeline(pipeline);
                mesh.geometry->bind(commands, mesh.indexType);
            }

            commands.setCullMode(material && material->doubleSided ? gpu::CullMode::None : gpu::CullMode::Back);

            push.baseColorTexture = isMasked ? m_assets.getShaderIndex(material->baseColor) : engine::assets::MaterialData::k_noTexture;
            push.alphaCutoff = material ? material->alphaCutoff : 0.5f;
            push.flutter = material ? material->flutter : 0.0f;
            push.repeat = material ? material->repeat : math::Vec2(1.0f);

            commands.pushConstants(&push, sizeof(push));
            commands.drawIndexed(section.indexCount, section.firstIndex, static_cast<int32_t>(mesh.firstVertex));
        }
    }

    gpu::GraphicsPipelineDesc& EntityDrawer::getPipeline(bool isMasked, bool isMoving)
    {
        return m_pipelines[(isMasked ? 1 : 0) + (isMoving ? 2 : 0)];
    }
} //namespace vlx::editor
