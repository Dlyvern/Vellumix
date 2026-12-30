#ifndef VLX_ENGINE_BACKGROUND_PICTURE_HPP
#define VLX_ENGINE_BACKGROUND_PICTURE_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/gpu/types.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
} //namespace vlx::graph

namespace vlx::engine
{
    class BackgroundPicture
    {
    public:
        static std::unique_ptr<BackgroundPicture> create(gpu::Format depthFormat);
        void preparePipelines(gpu::Device& device) const;

        void createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth);
        void releaseTargets();

        bool start(gpu::CommandList& commands, const math::Mat4& projection, bool bends);
        void markChanged(const gpu::Rect2D& rect);
        bool update(gpu::CommandList& commands);

        bool beginNearestFaces(gpu::CommandList& commands, const gpu::Rect2D& rect) const;
        void endNearestFaces(gpu::CommandList& commands) const;
        bool beginSurfaces(gpu::CommandList& commands, const gpu::Rect2D& rect) const;
        void endSurfaces(gpu::CommandList& commands) const;

        gpu::Extent2D getExtent() const;
        graph::TargetHandle getNearestFaces() const;
        graph::TargetHandle getSurfaces() const;
        uint32_t getPictureIndex() const;
        uint32_t getSurfacesIndex() const;
        uint32_t getNearestFacesIndex() const;
        float getClosenessScale() const;

    private:
        BackgroundPicture() = default;

        bool beginDepth(gpu::CommandList& commands, graph::TargetHandle target, bool keep) const;
        void endDepth(gpu::CommandList& commands, graph::TargetHandle target) const;

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_color;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_picture;
        graph::TargetHandle m_surfaces;
        graph::TargetHandle m_nearestFaces;
        gpu::GraphicsPipelineDesc m_picturePipeline;
        gpu::GraphicsPipelineDesc m_depthPipeline;
        std::vector<gpu::Rect2D> m_changed;
        float m_closenessScale{0.0f};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_BACKGROUND_PICTURE_HPP
