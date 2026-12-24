#ifndef VLX_EDITOR_ENTITY_PICKER_HPP
#define VLX_EDITOR_ENTITY_PICKER_HPP

#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/scene.hpp"

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::editor
{
    class EntityPicker
    {
    public:
        static std::unique_ptr<EntityPicker> create(gpu::Device& device, engine::AssetStore& assets);

        EntityPicker(const EntityPicker&) = delete;
        EntityPicker& operator=(const EntityPicker&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle viewport);

        void setScene(engine::Scene* scene);
        void setCamera(const engine::Camera* camera);

        void requestPick(uint32_t x, uint32_t y);
        std::optional<engine::Entity> takeResult();

    private:
        struct Request
        {
            uint32_t x{0};
            uint32_t y{0};
        };

        explicit EntityPicker(engine::AssetStore& assets);

        void collectResult();
        bool drawIds(gpu::CommandList& commands, gpu::Extent2D viewportExtent);

        engine::AssetStore& m_assets;
        engine::Scene* m_scene{nullptr};
        const engine::Camera* m_camera{nullptr};

        graph::TargetHandle m_ids;
        graph::TargetHandle m_depth;
        gpu::GraphicsPipelineDesc m_opaquePipeline;
        gpu::GraphicsPipelineDesc m_maskedPipeline;
        std::unique_ptr<gpu::Buffer> m_readback;

        std::optional<Request> m_request;
        std::optional<engine::Entity> m_result;

        uint64_t m_frame{0};
        uint64_t m_drawnFrame{0};
        bool m_inFlight{false};
        bool m_copyThisFrame{false};
        engine::Scene* m_drawnScene{nullptr};
        std::vector<engine::EntityId> m_drawnEntities;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_ENTITY_PICKER_HPP
