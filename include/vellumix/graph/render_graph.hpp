#ifndef VLX_GRAPH_RENDER_GRAPH_HPP
#define VLX_GRAPH_RENDER_GRAPH_HPP

#include "vellumix/core/profiler.hpp"
#include "vellumix/core/pool.hpp"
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

        TargetHandle createTarget(const TargetDesc& desc);
        void resizeTarget(TargetHandle target, gpu::Extent2D extent);

        TargetHandle getBackbuffer() const;
        gpu::Extent2D getExtent(TargetHandle target) const;
        uint32_t getTextureIndex(TargetHandle target) const;
        gpu::TextureHandle getTexture(TargetHandle target) const;

    private:
        struct Target
        {
            TargetDesc desc;
            std::unique_ptr<gpu::Texture> texture;
            gpu::Extent2D extent;
            bool sampled{false};
            bool kept{false};
        };

        struct RetiredTexture
        {
            std::unique_ptr<gpu::Texture> texture;
            uint64_t frame{0};
        };

        RenderGraph(gpu::Device& device, std::unique_ptr<gpu::CommandQueue> queue, gpu::Swapchain& swapchain);

        void recreateTarget(Target& target, gpu::Extent2D extent);
        void resizeFollowers(TargetHandle source, gpu::Extent2D extent);
        void updateBackbuffer();
        void releaseRetired();
        gpu::TextureHandle resolve(TargetHandle target, gpu::TextureHandle backbuffer) const;

        gpu::Device& m_device;
        std::unique_ptr<gpu::CommandQueue> m_queue;
        gpu::Swapchain& m_swapchain;

        std::vector<std::unique_ptr<RenderGraphPass>> m_passes;

        gpu::FrameStats m_lastStats;

        core::Pool<Target, TargetHandle> m_targets;
        std::vector<RetiredTexture> m_retired;
        TargetHandle m_backbuffer;
        uint64_t m_frame{0};
    };
} //namespace vlx::graph

#endif //VLX_GRAPH_RENDER_GRAPH_HPP