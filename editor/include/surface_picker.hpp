#ifndef VLX_EDITOR_SURFACE_PICKER_HPP
#define VLX_EDITOR_SURFACE_PICKER_HPP

#include "surface_depths.hpp"

#include "engine/camera.hpp"

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>
#include <optional>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::editor
{
    class SurfacePicker
    {
    public:
        struct Result
        {
            math::Vec2 place{0.0f};
            std::optional<SurfacePoint> surface;
        };

        static std::unique_ptr<SurfacePicker> create(gpu::Device& device);

        SurfacePicker(const SurfacePicker&) = delete;
        SurfacePicker& operator=(const SurfacePicker&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle sceneDepth);

        void setCamera(const engine::Camera* camera);

        void request(math::Vec2 place);
        std::optional<Result> takeResult();

    private:
        struct Drawn
        {
            math::Vec2 place{0.0f};
            SurfaceDepths::View view;
            uint64_t frame{0};
        };

        SurfacePicker() = default;

        void collect();
        void draw(gpu::CommandList& commands, const graph::RenderGraph& graph);

        gpu::GraphicsPipelineDesc m_pipeline;
        std::unique_ptr<gpu::Buffer> m_readback;
        const engine::Camera* m_camera{nullptr};
        graph::TargetHandle m_sceneDepth;
        graph::TargetHandle m_depths;

        std::optional<math::Vec2> m_request;
        std::optional<Drawn> m_drawn;
        std::optional<Result> m_result;
        uint64_t m_frame{0};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SURFACE_PICKER_HPP
