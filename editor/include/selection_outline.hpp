#ifndef VLX_EDITOR_SELECTION_OUTLINE_HPP
#define VLX_EDITOR_SELECTION_OUTLINE_HPP

#include "entity_drawer.hpp"

#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/scene.hpp"
#include "engine/scene_renderer.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::editor
{
    class SelectionOutline
    {
    public:
        static std::unique_ptr<SelectionOutline> create(gpu::Device& device, const engine::AssetStore& assets, const engine::SceneRenderer& renderer, gpu::Format colorFormat);

        SelectionOutline(const SelectionOutline&) = delete;
        SelectionOutline& operator=(const SelectionOutline&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle output);

        void setCamera(const engine::Camera* camera);
        void setEntity(engine::Entity entity);

    private:
        SelectionOutline() = default;

        bool drawMask(gpu::CommandList& commands);
        void drawOutline(gpu::CommandList& commands, uint32_t maskTexture);

        std::unique_ptr<EntityDrawer> m_drawer;
        const engine::Camera* m_camera{nullptr};
        engine::Entity m_entity;
        graph::TargetHandle m_mask;
        gpu::GraphicsPipelineDesc m_outlinePipeline;
        math::Vec4 m_color{0.716f, 0.578f, 0.342f, 1.0f};
        int32_t m_width{2};
        bool m_hasMask{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SELECTION_OUTLINE_HPP
