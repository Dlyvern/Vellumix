#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <chrono>

namespace vlx::graph
{
    std::unique_ptr<RenderGraph> RenderGraph::create(gpu::Device& device, gpu::Swapchain& swapchain)
    {
        auto queue = gpu::CommandQueue::create(device);

        if (!queue)
            return nullptr;

        return std::unique_ptr<RenderGraph>(new RenderGraph(device, std::move(queue), swapchain));
    }

    RenderGraph::RenderGraph(gpu::Device& device, std::unique_ptr<gpu::CommandQueue> queue, gpu::Swapchain& swapchain) :
    m_device(device), m_queue(std::move(queue)), m_swapchain(swapchain)
    {

    }

    RenderGraph::~RenderGraph()
    {
        m_device.waitIdle();
    }

    void RenderGraph::addPass(std::unique_ptr<RenderGraphPass> pass)
    {
        m_passes.push_back(std::move(pass));
    }

    void RenderGraph::execute(core::CpuProfiler* profiler)
    {
        if(m_passes.empty())
            return;

        using Clock = std::chrono::steady_clock;
        using Milliseconds = std::chrono::duration<float, std::milli>;

        gpu::CommandList* recording{nullptr};

        {
            core::CpuZone zone(profiler, "Fence wait");
            recording = &m_queue->begin();
        }

        gpu::CommandList& commands = *recording;

        gpu::TextureHandle backbuffer;
        float acquireWaitMs{0.0f};

        {
            core::CpuZone zone(profiler, "Acquire");
            const auto acquireStart = Clock::now();
            backbuffer = m_swapchain.acquireImage();
            acquireWaitMs = Milliseconds(Clock::now() - acquireStart).count();
        }

        if(!backbuffer.valid())
            return;

        updateDepth();

        const auto depth = m_depth ? m_depth->getHandle() : gpu::TextureHandle{};

        for (const auto& pass : m_passes)
        {
            core::CpuZone cpuZone(profiler, pass->name);
            gpu::GpuZone gpuZone(commands, pass->name);

            if(!commands.beginRendering(backbuffer, pass->clear, pass->useDepth ? depth : gpu::TextureHandle{}))
                continue;

            if (pass->execute)
                pass->execute(commands);

            commands.endRendering();
        }

        {
            core::CpuZone zone(profiler, "Submit");

            if(!m_queue->submit(commands, &m_swapchain))
                return;
        }

        core::CpuZone presentZone(profiler, "Present");

        const auto presentStart = Clock::now();
        m_swapchain.present();

        m_lastStats = m_queue->getLastFrameStats();
        m_lastStats.passCount = static_cast<uint32_t>(m_passes.size());
        m_lastStats.acquireWaitMs = acquireWaitMs;
        m_lastStats.presentWaitMs = Milliseconds(Clock::now() - presentStart).count();
    }

    const gpu::FrameStats& RenderGraph::getLastFrameStats() const
    {
        return m_lastStats;
    }

    void RenderGraph::updateDepth()
    {
        const auto extent = m_swapchain.getExtent();

        if(m_depth && extent.width == m_depthExtent.width && extent.height == m_depthExtent.height)
            return;

        gpu::TextureDesc desc;
        desc.format = k_depthFormat;
        desc.extent = extent;
        desc.usage = gpu::TextureUsage::DepthTarget;

        if(m_depth)
        {
            m_device.waitIdle();
            m_depth.reset();
        }

        m_depth = gpu::Texture::create(m_device, desc);
        m_depthExtent = extent;
    }
} //namespace vlx::graph