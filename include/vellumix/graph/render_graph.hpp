#ifndef VLX_GRAPH_RENDER_GRAPH_HPP
#define VLX_GRAPH_RENDER_GRAPH_HPP

#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/gpu/texture.hpp"

#include "render_graph_pass.hpp"

#include <memory>
#include <vector>

namespace vlx::graph
{
    class RenderGraph
    {
    public:
        static constexpr gpu::Format k_depthFormat = gpu::Format::D32Sfloat;

        static std::unique_ptr<RenderGraph> create(gpu::Device& device, gpu::Swapchain& swapchain);
        ~RenderGraph();
        RenderGraph(const RenderGraph&) = delete;
        RenderGraph& operator=(const RenderGraph&) = delete;

        void execute(core::CpuProfiler* profiler = nullptr);

        void addPass(std::unique_ptr<RenderGraphPass> pass);

        const gpu::FrameStats& getLastFrameStats() const;

    private:
        RenderGraph(gpu::Device& device, std::unique_ptr<gpu::CommandQueue> queue, gpu::Swapchain& swapchain);

        void updateDepth();

        gpu::Device& m_device;
        std::unique_ptr<gpu::CommandQueue> m_queue;
        gpu::Swapchain& m_swapchain;

        //TODO becomes one of the named targets when passes declare what they use
        std::unique_ptr<gpu::Texture> m_depth;
        gpu::Extent2D m_depthExtent;

        std::vector<std::unique_ptr<RenderGraphPass>> m_passes;

        gpu::FrameStats m_lastStats;
    };
} //namespace vlx::graph

#endif //VLX_GRAPH_RENDER_GRAPH_HPP