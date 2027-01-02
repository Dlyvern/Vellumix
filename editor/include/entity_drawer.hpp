#ifndef VLX_EDITOR_ENTITY_DRAWER_HPP
#define VLX_EDITOR_ENTITY_DRAWER_HPP

#include "engine/asset_store.hpp"
#include "engine/components/own_materials.hpp"
#include "engine/scene.hpp"
#include "engine/scene_renderer.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/gpu/shader.hpp"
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
            std::optional<engine::SceneRenderer::DrawnObject> drawn;
        };

        struct View
        {
            math::Mat4 viewProjection{1.0f};
            math::Vec3 position{0.0f};
        };

        static std::unique_ptr<EntityDrawer> create(const engine::AssetStore& assets, const engine::SceneRenderer& renderer, gpu::GraphicsPipelineDesc pipeline);

        EntityDrawer(const EntityDrawer&) = delete;
        EntityDrawer& operator=(const EntityDrawer&) = delete;

        void preparePipelines(gpu::Device& device) const;
        std::optional<Shape> findShape(engine::Entity entity) const;
        void draw(gpu::CommandList& commands, const View& view, const Shape& shape, uint32_t entityValue = 1);

    private:
        EntityDrawer(const engine::AssetStore& assets, const engine::SceneRenderer& renderer);

        gpu::GraphicsPipelineDesc& getPipeline(bool isMasked, bool isMoving);
        const engine::SceneProgram* findCutOutProgram(const engine::Material* material) const;
        bool drawWithHoles(gpu::CommandList& commands, const View& view, const Shape& shape, const engine::MeshSection& section, engine::MaterialId material, uint32_t entityValue);
        static void drawSection(gpu::CommandList& commands, const engine::Mesh& mesh, const engine::MeshSection& section, const engine::Material* material);

        const engine::AssetStore& m_assets;
        const engine::SceneRenderer& m_renderer;
        std::array<gpu::GraphicsPipelineDesc, 4> m_pipelines;
        gpu::Shader m_meshShader;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_ENTITY_DRAWER_HPP
