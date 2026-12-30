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

        PassGroupHandle beginGroup();
        void endGroup();
        void setEnabled(PassGroupHandle group, bool enabled);

        const gpu::FrameStats& getLastFrameStats() const;

        TargetHandle createTarget(const TargetDesc& desc);
        void resizeTarget(TargetHandle target, gpu::Extent2D extent);

        TargetHandle getBackbuffer() const;
        gpu::Extent2D getExtent(TargetHandle target) const;
        gpu::Format getFormat(TargetHandle target) const;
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

        struct Pass
        {
            std::unique_ptr<RenderGraphPass> pass;
            PassGroupHandle group;
        };

        struct PassGroup
        {
            bool enabled{true};
        };

        RenderGraph(gpu::Device& device, std::unique_ptr<gpu::CommandQueue> queue, gpu::Swapchain& swapchain);

        void recreateTarget(Target& target, gpu::Extent2D extent);
        void resizeFollowers(TargetHandle source, gpu::Extent2D extent);
        void updateBackbuffer();
        uint32_t recordPasses(gpu::CommandList& commands, core::CpuProfiler* profiler);
        gpu::TextureHandle resolve(TargetHandle target) const;

        gpu::Device& m_device;
        std::unique_ptr<gpu::CommandQueue> m_queue;
        gpu::Swapchain& m_swapchain;

        std::vector<Pass> m_passes;
        core::Pool<PassGroup, PassGroupHandle> m_groups;
        PassGroupHandle m_currentGroup;

        gpu::FrameStats m_lastStats;

        core::Pool<Target, TargetHandle> m_targets;
        TargetHandle m_backbuffer;
        gpu::TextureHandle m_backbufferTexture;
    };
} //namespace vlx::graph

#endif //VLX_GRAPH_RENDER_GRAPH_HPP