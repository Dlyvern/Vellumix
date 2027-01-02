#include "entity_picker.hpp"

#include "engine/components/static_mesh.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/frustum.hpp"

#include <cstdint>
#include <utility>

namespace vlx::editor
{
    namespace
    {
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

    std::unique_ptr<EntityPicker> EntityPicker::create(gpu::Device& device, const engine::AssetStore& assets, const engine::SceneRenderer& renderer)
    {
        gpu::GraphicsPipelineDesc pipeline;
        pipeline.fragmentShader = gpu::loadShader("entity_id.frag");
        pipeline.colorFormat = gpu::Format::R32Sfloat;
        pipeline.depthFormat = graph::RenderGraph::k_depthFormat;

        auto drawer = EntityDrawer::create(assets, renderer, std::move(pipeline));
        auto readback = gpu::Buffer::create(device, {gpu::BufferUsage::Readback, nullptr, sizeof(float)});

        if(!drawer || !readback)
            return nullptr;

        drawer->preparePipelines(device);

        auto picker = std::unique_ptr<EntityPicker>(new EntityPicker());
        picker->m_drawer = std::move(drawer);
        picker->m_readback = std::move(readback);
        return picker;
    }

    void EntityPicker::addPasses(graph::RenderGraph& graph, graph::TargetHandle viewport)
    {
        m_ids = graph.createTarget({"Entity ID", gpu::Format::R32Sfloat, {1, 1}});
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

        const auto value = static_cast<uint32_t>(*static_cast<const float*>(mapped));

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

        const EntityDrawer::View view{makePickMatrix(request.x, request.y, viewportExtent) * m_camera->getProjectionMatrix() * m_camera->getViewMatrix(), m_camera->getPosition()};
        const math::Frustum frustum = math::makeFrustum(view.viewProjection);

        m_drawnEntities.clear();
        m_drawnScene = m_scene;

        m_scene->each<engine::components::StaticMesh>([&](engine::Entity entity, const engine::components::StaticMesh&)
        {
            const std::optional<EntityDrawer::Shape> shape = m_drawer->findShape(entity);

            if(!shape || !math::intersects(frustum, shape->bounds))
                return;

            m_drawnEntities.push_back(entity.getId());
            m_drawer->draw(commands, view, *shape, static_cast<uint32_t>(m_drawnEntities.size()));
        });

        m_inFlight = true;
        m_drawnFrame = m_frame;
        return true;
    }
} //namespace vlx::editor
