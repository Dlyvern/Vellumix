#ifndef VLX_EDITOR_ENTITY_DRAWER_HPP
#define VLX_EDITOR_ENTITY_DRAWER_HPP

#include "engine/asset_store.hpp"
#include "engine/components/own_materials.hpp"
#include "engine/scene.hpp"
#include "engine/scene_renderer.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>

namespace vlx::editor
{
    class EntityDrawer
    {
    public:
        struct Shape
        {
            const engine::Mesh* mesh{nullptr};
            const engine::components::OwnMaterials* ownMaterials{nullptr};
            math::Mat4 model{1.0f};
            math::AABB bounds;
            std::optional<engine::SceneRenderer::MovingPlant> plant;
        };

        static std::unique_ptr<EntityDrawer> create(const engine::AssetStore& assets, const engine::SceneRenderer& renderer, gpu::GraphicsPipelineDesc pipeline);

        EntityDrawer(const EntityDrawer&) = delete;
        EntityDrawer& operator=(const EntityDrawer&) = delete;

        void preparePipelines(gpu::Device& device) const;
        std::optional<Shape> findShape(engine::Entity entity) const;
        void draw(gpu::CommandList& commands, const math::Mat4& viewProjection, const Shape& shape, uint32_t entityValue = 0);

    private:
        EntityDrawer(const engine::AssetStore& assets, const engine::SceneRenderer& renderer);

        gpu::GraphicsPipelineDesc& getPipeline(bool isMasked, bool isMoving);

        const engine::AssetStore& m_assets;
        const engine::SceneRenderer& m_renderer;
        std::array<gpu::GraphicsPipelineDesc, 4> m_pipelines;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_ENTITY_DRAWER_HPP
