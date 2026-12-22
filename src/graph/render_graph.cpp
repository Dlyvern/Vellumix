#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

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

    void RenderGraph::addPass(std::unique_ptr<RenderGraphPass> pass)
    {
        m_passes.push_back(std::move(pass));
    }

    void RenderGraph::execute()
    {
        if(m_passes.empty())    
            return;
        
        auto& commands = m_queue->begin();

        auto backbuffer = m_swapchain.acquireImage();

        if(!backbuffer.valid())
            return;

        updateDepth();

        const auto depth = m_depth ? m_depth->getHandle() : gpu::TextureHandle{};
        
        for (const auto& pass : m_passes)
        {
            if(!commands.beginRendering(backbuffer, pass->clear, depth))
                continue;

            if (pass->execute)
                pass->execute(commands);

            commands.endRendering();
        }

        m_queue->submit(commands, &m_swapchain);

        m_swapchain.present();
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

        // Old one first, destroy waits for the GPU to finish with it
        m_depth.reset();
        m_depth = gpu::Texture::create(m_device, desc);
        m_depthExtent = extent;
    }
} //namespace vlx::graph