#ifndef VLX_ENGINE_SCREEN_MOTION_HPP
#define VLX_ENGINE_SCREEN_MOTION_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
} //namespace vlx::graph

namespace vlx::engine
{
    class ScreenMotion
    {
    public:
        static constexpr gpu::Format k_motionFormat = gpu::Format::RG16Sfloat;
        static constexpr gpu::Format k_depthFormat = gpu::Format::R32Sfloat;
        static constexpr gpu::Format k_doubtFormat = gpu::Format::R8Unorm;

        static std::unique_ptr<ScreenMotion> create();
        void preparePipelines(gpu::Device& device) const;

        void createTargets(graph::RenderGraph& graph, graph::TargetHandle solidDepth, graph::TargetHandle solidMotion);
        void releaseTargets();

        void showSolidOnly();
        bool copySolid(gpu::CommandList& commands);
        std::vector<gpu::ColorAttachment> getAttachments() const;
        void showTranslucent(gpu::CommandList& commands);

        std::vector<graph::TargetHandle> getReadTargets() const;
        graph::TargetHandle getDepth() const;
        graph::TargetHandle getMotion() const;
        uint32_t getDoubtIndex() const;
        uint32_t getSolidMotionIndex() const;

    private:
        ScreenMotion() = default;

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_solidDepth;
        graph::TargetHandle m_solidMotion;
        graph::TargetHandle m_motion;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_doubt;
        gpu::GraphicsPipelineDesc m_copyPipeline;
        bool m_showsTranslucent{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCREEN_MOTION_HPP
