#include "entity_drawer.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/math/frustum.hpp"

#include <array>
#include <cstddef>
#include <cstring>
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
        drawer->m_meshShader = gpu::loadShader("static_mesh.vert");

        if(drawer->m_meshShader.empty())
            return nullptr;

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
        shape.drawn = m_renderer.findDrawnObject(entity);
        shape.bounds = shape.plant ? shape.plant->bounds : math::transform(mesh->bounds, shape.model);
        return shape;
    }

    void EntityDrawer::draw(gpu::CommandList& commands, const View& view, const Shape& shape, uint32_t entityValue)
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
        push.matrix = shape.plant ? view.viewProjection : view.viewProjection * shape.model * mesh.grid.toMatrix();
        push.entityValue = entityValue;

        if(shape.plant)
        {
            push.objects = shape.plant->objects;
            push.object = shape.plant->object;
            push.wind = shape.plant->wind;
        }

        commands.setFrontFace(math::isMirrored(shape.model) ? gpu::FrontFace::Clockwise : gpu::FrontFace::CounterClockwise);

        const gpu::GraphicsPipelineDesc* boundPipeline = nullptr;
        const math::Frustum frustum = math::makeFrustum(view.viewProjection * shape.model);

        for(const engine::MeshSection& section : mesh.sections)
        {
            if(section.bounds && !math::intersects(frustum, *section.bounds))
                continue;

            const engine::MaterialId materialId = shape.ownMaterials ? shape.ownMaterials->replace(section.material, m_assets) : section.material;

            if(drawWithHoles(commands, view, shape, section, materialId, entityValue))
            {
                boundPipeline = nullptr;
                continue;
            }

            const engine::Material* material = m_assets.get(materialId);
            const bool isMasked = material && material->alphaMode == engine::assets::AlphaMode::Mask;
            const gpu::GraphicsPipelineDesc& pipeline = getPipeline(isMasked, shape.plant.has_value());

            if(&pipeline != std::exchange(boundPipeline, &pipeline))
            {
                commands.bindPipeline(pipeline);
                mesh.geometry->bind(commands, mesh.indexType);
            }

            push.baseColorTexture = isMasked ? m_assets.getShaderIndex(material->baseColor) : engine::assets::MaterialData::k_noTexture;
            push.alphaCutoff = material ? material->alphaCutoff : 0.5f;
            push.flutter = material ? material->flutter : 0.0f;
            push.repeat = material ? material->repeat : math::Vec2(1.0f);

            commands.pushConstants(&push, sizeof(push));
            drawSection(commands, mesh, section, material);
        }
    }

    const engine::SceneProgram* EntityDrawer::findCutOutProgram(const engine::Material* material) const
    {
        if(!material || !material->usesProgram() || material->alphaMode != engine::assets::AlphaMode::Mask)
            return nullptr;

        const engine::ScenePrograms& programs = m_assets.getPrograms();
        const engine::SceneProgram* program = programs.get(programs.find(material->shader));
        const bool fits = program && !program->cutOutMask.empty() && program->valueCount == material->shaderValues.size();
        return fits ? program : nullptr;
    }

    bool EntityDrawer::drawWithHoles(gpu::CommandList& commands, const View& view, const Shape& shape, const engine::MeshSection& section, engine::MaterialId materialId, uint32_t entityValue)
    {
        struct PushConstants
        {
            math::Mat4 viewProjection;
            uint64_t objects;
            uint64_t materials;
            float value;
            uint32_t padding;
            uint64_t instances;
            uint64_t wind;
            uint64_t boxValues;
            math::Vec3 viewer;
            float materialTime;
        };

        static_assert(offsetof(PushConstants, value) == 80 && offsetof(PushConstants, boxValues) == 104 && sizeof(PushConstants) == 128, "PushConstants must match static_mesh.vert and object_mask.frag");

        const engine::Material* material = m_assets.get(materialId);
        const engine::SceneProgram* program = findCutOutProgram(material);
        const std::optional<uint32_t> materialIndex = program && shape.drawn ? m_renderer.findMaterialIndex(materialId) : std::nullopt;

        if(!materialIndex)
            return false;

        const std::array<uint32_t, 2> instance{shape.drawn->object, *materialIndex};
        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(instance));

        if(!memory.valid())
            return false;

        std::memcpy(memory.data, instance.data(), sizeof(instance));

        PushConstants push{};
        push.viewProjection = view.viewProjection;
        push.objects = shape.drawn->objects;
        push.materials = shape.drawn->materials;
        push.value = static_cast<float>(entityValue);
        push.instances = memory.deviceAddress;
        push.wind = shape.plant ? shape.plant->wind : 0;
        push.boxValues = shape.drawn->boxValues;
        push.viewer = view.position;
        push.materialTime = shape.drawn->materialTime;

        gpu::GraphicsPipelineDesc pipeline = getPipeline(true, shape.plant.has_value());
        pipeline.vertexShader = m_meshShader;
        pipeline.fragmentShader = program->cutOutMask;

        commands.bindPipeline(pipeline);
        shape.mesh->geometry->bind(commands, shape.mesh->indexType);
        commands.pushConstants(&push, sizeof(push));
        drawSection(commands, *shape.mesh, section, material);
        return true;
    }

    void EntityDrawer::drawSection(gpu::CommandList& commands, const engine::Mesh& mesh, const engine::MeshSection& section, const engine::Material* material)
    {
        commands.setCullMode(material && material->doubleSided ? gpu::CullMode::None : gpu::CullMode::Back);
        commands.drawIndexed(section.indexCount, section.firstIndex, static_cast<int32_t>(mesh.firstVertex + section.vertexOffset));
    }

    gpu::GraphicsPipelineDesc& EntityDrawer::getPipeline(bool isMasked, bool isMoving)
    {
        return m_pipelines[(isMasked ? 1 : 0) + (isMoving ? 2 : 0)];
    }
} //namespace vlx::editor
