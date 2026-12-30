#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include "vellumix/core/log.hpp"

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
        Target backbuffer;
        backbuffer.desc.name = "Backbuffer";
        backbuffer.desc.format = m_swapchain.getImageFormat();
        backbuffer.extent = m_swapchain.getExtent();

        m_backbuffer = m_targets.add(std::move(backbuffer));
    }

    RenderGraph::~RenderGraph()
    {
        m_device.waitIdle();
    }

    void RenderGraph::addPass(std::unique_ptr<RenderGraphPass> pass)
    {
        for(const TargetHandle read : pass->reads)
        {
            Target* target = m_targets.get(read);

            if(!target || target->sampled)
                continue;

            target->sampled = true;

            if(target->desc.format == k_depthFormat)
                recreateTarget(*target, target->extent);
        }

        if(Target* depth = m_targets.get(pass->depth); depth && pass->keepDepth)
            depth->kept = true;

        m_passes.push_back({std::move(pass), m_currentGroup});
    }

    PassGroupHandle RenderGraph::beginGroup()
    {
        m_currentGroup = m_groups.add({});
        return m_currentGroup;
    }

    void RenderGraph::endGroup()
    {
        m_currentGroup = {};
    }

    void RenderGraph::setEnabled(PassGroupHandle group, bool enabled)
    {
        if(PassGroup* found = m_groups.get(group))
            found->enabled = enabled;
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

        float acquireWaitMs{0.0f};

        {
            core::CpuZone zone(profiler, "Acquire");
            const auto acquireStart = Clock::now();
            m_backbufferTexture = m_swapchain.acquireImage();
            acquireWaitMs = Milliseconds(Clock::now() - acquireStart).count();
        }

        if(!m_backbufferTexture.valid())
            return;

        updateBackbuffer();

        const uint32_t passCount = recordPasses(commands, profiler);
        m_backbufferTexture = {};

        {
            core::CpuZone zone(profiler, "Submit");

            if(!m_queue->submit(commands, &m_swapchain))
                return;
        }

        core::CpuZone presentZone(profiler, "Present");

        const auto presentStart = Clock::now();
        m_swapchain.present();

        m_lastStats = m_queue->getLastFrameStats();
        m_lastStats.passCount = passCount;
        m_lastStats.acquireWaitMs = acquireWaitMs;
        m_lastStats.presentWaitMs = Milliseconds(Clock::now() - presentStart).count();
    }

    uint32_t RenderGraph::recordPasses(gpu::CommandList& commands, core::CpuProfiler* profiler)
    {
        uint32_t passCount{0};

        for(const auto& [pass, groupHandle] : m_passes)
        {
            if(const PassGroup* group = m_groups.get(groupHandle); group && !group->enabled)
                continue;

            ++passCount;
            core::CpuZone cpuZone(profiler, pass->name);
            gpu::GpuZone gpuZone(commands, pass->name);

            for(const TargetHandle read : pass->reads)
            {
                const gpu::TextureHandle texture = resolve(read);

                if(texture.valid())
                    commands.transition(texture, gpu::TextureState::Sampled);
            }

            if(!pass->color.valid() && !pass->depth.valid())
            {
                if(pass->execute)
                    pass->execute(commands);

                continue;
            }

            const Target* depthTarget = m_targets.get(pass->depth);
            const gpu::DepthAttachment depth{resolve(pass->depth), depthTarget && (depthTarget->sampled || depthTarget->kept), pass->keepDepth};

            if(!commands.beginRendering(resolve(pass->color), pass->clear, depth))
                continue;

            if (pass->execute)
                pass->execute(commands);

            commands.endRendering();
        }

        return passCount;
    }

    const gpu::FrameStats& RenderGraph::getLastFrameStats() const
    {
        return m_lastStats;
    }

    TargetHandle RenderGraph::createTarget(const TargetDesc& desc)
    {
        if(desc.format == gpu::Format::Undefined)
        {
            VLX_ERROR("Render target {} has no format", desc.name);
            return {};
        }

        gpu::Extent2D extent = desc.extent;

        if(desc.sizeOf.valid())
        {
            const Target* source = m_targets.get(desc.sizeOf);

            if(!source)
            {
                VLX_ERROR("Render target {} follows a target that does not exist", desc.name);
                return {};
            }

            extent = source->extent;
        }

        Target target;
        target.desc = desc;

        const TargetHandle handle = m_targets.add(std::move(target));
        recreateTarget(*m_targets.get(handle), extent);

        return handle;
    }

    void RenderGraph::resizeTarget(TargetHandle target, gpu::Extent2D extent)
    {
        if(target == m_backbuffer)
        {
            VLX_ERROR("The backbuffer is resized by the swapchain");
            return;
        }

        Target* found = m_targets.get(target);

        if(!found)
        {
            VLX_ERROR("Resizing a render target that does not exist");
            return;
        }

        if(found->extent.width == extent.width && found->extent.height == extent.height)
            return;

        recreateTarget(*found, extent);
        resizeFollowers(target, extent);
    }

    TargetHandle RenderGraph::getBackbuffer() const
    {
        return m_backbuffer;
    }

    gpu::Extent2D RenderGraph::getExtent(TargetHandle target) const
    {
        const Target* found = m_targets.get(target);
        return found ? found->extent : gpu::Extent2D{};
    }

    gpu::Format RenderGraph::getFormat(TargetHandle target) const
    {
        const Target* found = m_targets.get(target);
        return found ? found->desc.format : gpu::Format::Undefined;
    }

    uint32_t RenderGraph::getTextureIndex(TargetHandle target) const
    {
        if(target == m_backbuffer)
        {
            VLX_ERROR("The backbuffer can not be sampled");
            return 0;
        }

        const Target* found = m_targets.get(target);
        return found && found->texture ? found->texture->getIndex() : 0;
    }

    gpu::TextureHandle RenderGraph::getTexture(TargetHandle target) const
    {
        if(target == m_backbuffer && !m_backbufferTexture.valid())
        {
            VLX_ERROR("The backbuffer texture changes every frame, only a pass can ask for it");
            return {};
        }

        return resolve(target);
    }

    void RenderGraph::recreateTarget(Target& target, gpu::Extent2D extent)
    {
        target.texture.reset();
        target.extent = extent;

        if(extent.width == 0 || extent.height == 0)
            return;

        gpu::TextureDesc desc;
        desc.format = target.desc.format;
        desc.extent = extent;
        if(target.desc.format != k_depthFormat)
            desc.usage = target.desc.storage ? gpu::TextureUsage::StorageColorTarget : gpu::TextureUsage::ColorTarget;
        else
            desc.usage = target.sampled ? gpu::TextureUsage::SampledDepthTarget : gpu::TextureUsage::DepthTarget;

        target.texture = gpu::Texture::create(m_device, desc);

        if(!target.texture)
            VLX_ERROR("Failed to create render target {}", target.desc.name);
    }

    void RenderGraph::resizeFollowers(TargetHandle source, gpu::Extent2D extent)
    {
        m_targets.forEachWithHandle([&](TargetHandle handle, Target& target)
        {
            if(target.desc.sizeOf != source)
                return;

            if(target.extent.width != extent.width || target.extent.height != extent.height)
                recreateTarget(target, extent);

            resizeFollowers(handle, extent);
        });
    }

    void RenderGraph::updateBackbuffer()
    {
        Target* backbuffer = m_targets.get(m_backbuffer);
        const gpu::Extent2D extent = m_swapchain.getExtent();

        if(extent.width == backbuffer->extent.width && extent.height == backbuffer->extent.height)
            return;

        backbuffer->extent = extent;
        resizeFollowers(m_backbuffer, extent);
    }

    gpu::TextureHandle RenderGraph::resolve(TargetHandle target) const
    {
        if(!target.valid())
            return {};

        if(target == m_backbuffer)
            return m_backbufferTexture;

        const Target* found = m_targets.get(target);
        return found && found->texture ? found->texture->getHandle() : gpu::TextureHandle{};
    }
} //namespace vlx::graph
