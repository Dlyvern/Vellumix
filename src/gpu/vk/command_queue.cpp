#include "vellumix/gpu/command_queue.hpp"

#include "context.hpp"
#include "device_impl.hpp"
#include "command_list_impl.hpp"
#include "swapchain_impl.hpp"
#include "vk_errors.hpp"
#include "vellumix/core/log.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace vlx::gpu
{

    struct FrameSlot
    {
        VkCommandPool pool{VK_NULL_HANDLE};
        VkCommandBuffer commandBuffer{VK_NULL_HANDLE};
        VkFence fence{VK_NULL_HANDLE};
        BufferHandle frameMemory;
        std::unique_ptr<CommandList> commands;
        std::vector<vk::Deletion> deletions;

        void runDeletions()
        {
            for(const vk::Deletion& deletion : deletions)
                deletion();

            deletions.clear();
        }
    };

    struct CommandQueue::Impl
    {
        vk::Context* context{nullptr};
        vk::BufferPool* bufferPool{nullptr};
        vk::Uploader* uploader{nullptr};
        vk::DeletionQueue* deletions{nullptr};
        vk::PipelinePool* pipelinePool{nullptr};
        std::array<FrameSlot, k_framesInFlight> slots;
        uint32_t current{0};
        static constexpr uint64_t k_frameMemorySize = 8 * 1024 * 1024;

        static constexpr uint32_t k_maxQueries = 128;

        float fenceWaitMs{0.0f};
        uint64_t frameMemoryPeak{0};
        FrameStats lastStats;

        std::vector<uint64_t> queryResults;

        ~Impl()
        {
            clear();
        }

        void readTimestamps(CommandList::Impl& commands)
        {
            if(!commands.queryPool)
                return;

            VkDevice device = context->getDevice();
            const uint32_t count = commands.queryCount;
            constexpr VkDeviceSize stride = 2 * sizeof(uint64_t);

            VkResult result = vkGetQueryPoolResults(device, commands.queryPool, 0, count, count * stride, queryResults.data(), stride,
                VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);

            if(result != VK_SUCCESS && result != VK_NOT_READY)
                VLX_ERROR("Failed to read GPU timestamps: {}", vk::vkResultToString(result));
            else
            {
                const uint64_t mask = context->getTimestampMask();
                const double period = context->getTimestampPeriod();

                auto available = [&](uint32_t query)
                {
                    return queryResults[query * 2 + 1] != 0;
                };

                auto elapsedMs = [&](uint32_t begin, uint32_t end)
                {
                    const uint64_t ticks = (queryResults[end * 2] - queryResults[begin * 2]) & mask;
                    return static_cast<float>(static_cast<double>(ticks) * period / 1'000'000.0);
                };

                if(available(CommandList::Impl::k_frameBeginQuery) && available(CommandList::Impl::k_frameEndQuery))
                {
                    commands.finishedFrameMs = elapsedMs(CommandList::Impl::k_frameBeginQuery, CommandList::Impl::k_frameEndQuery);

                    commands.finishedZones.resize(commands.zoneCount);

                    for(uint32_t i = 0; i < commands.zoneCount; ++i)
                    {
                        const CommandList::Impl::ZoneRecord& zone = commands.zones[i];
                        GpuZoneStats& stats = commands.finishedZones[i];

                        stats.name = zone.name;
                        stats.depth = zone.depth;
                        stats.work = zone.work;
                        stats.ms = available(zone.beginQuery) && available(zone.endQuery) ? elapsedMs(zone.beginQuery, zone.endQuery) : 0.0f;
                    }
                }
            }

            vkResetQueryPool(device, commands.queryPool, 0, commands.queryCapacity);
        }

        void clear()
        {
            if(!context)
                return;

            vkDeviceWaitIdle(context->getDevice());

            for(int index = 0; index < slots.size(); ++index)
            {
                slots[index].runDeletions();

                if(slots[index].pool)
                    vkDestroyCommandPool(context->getDevice(), slots[index].pool, nullptr);

                if(slots[index].fence)
                    vkDestroyFence(context->getDevice(), slots[index].fence, nullptr);

                if(slots[index].frameMemory.valid())
                    bufferPool->destroy(slots[index].frameMemory);

                if(slots[index].commands && slots[index].commands->impl().queryPool)
                    vkDestroyQueryPool(context->getDevice(), slots[index].commands->impl().queryPool, nullptr);
            }
        }
    };

    std::unique_ptr<CommandQueue> CommandQueue::create(Device& device)
    {
        auto impl = std::make_unique<Impl>();
        impl->context = device.impl().context.get();
        impl->bufferPool = device.impl().bufferPool.get();
        impl->uploader = device.impl().uploader.get();
        impl->deletions = device.impl().deletions.get();
        impl->pipelinePool = device.impl().pipelinePool.get();

        try
        {
            VkCommandPoolCreateInfo commandPoolCI{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
            commandPoolCI.queueFamilyIndex = impl->context->getQueueFamily();

            VkCommandBufferAllocateInfo commandBufferAllocateInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            commandBufferAllocateInfo.commandBufferCount = 1;
            commandBufferAllocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;

            VkFenceCreateInfo fenceCI{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fenceCI.flags = VK_FENCE_CREATE_SIGNALED_BIT;

            for(int index = 0; index < impl->slots.size(); ++index)
            {
                if(VkResult result = vkCreateCommandPool(impl->context->getDevice(), &commandPoolCI, nullptr, &impl->slots[index].pool);
                    result != VK_SUCCESS)
                    throw std::runtime_error("Failed to create command pool: " + vk::vkResultToString(result));

                commandBufferAllocateInfo.commandPool = impl->slots[index].pool;

                if(VkResult result = vkAllocateCommandBuffers(impl->context->getDevice(), &commandBufferAllocateInfo,
                    &impl->slots[index].commandBuffer); result != VK_SUCCESS)
                    throw std::runtime_error("Failed to allocate command buffers: " + vk::vkResultToString(result));

                if(VkResult result = vkCreateFence(impl->context->getDevice(), &fenceCI, nullptr, &impl->slots[index].fence);
                    result != VK_SUCCESS)
                    throw std::runtime_error("Failed to create fence: " + vk::vkResultToString(result));

                impl->slots[index].frameMemory = impl->bufferPool->createMapped(Impl::k_frameMemorySize);

                if(!impl->slots[index].frameMemory.valid())
                    throw std::runtime_error("Failed to create frame memory");

                auto commandListImpl = std::make_unique<CommandList::Impl>();
                commandListImpl->commandBuffer = impl->slots[index].commandBuffer;
                commandListImpl->texturePool = device.impl().texturePool.get();
                commandListImpl->pipelinePool =
                    device.impl().pipelinePool.get();
                commandListImpl->bufferPool = device.impl().bufferPool.get();
                commandListImpl->bindlessSet = device.impl().bindlessSet.get();

                const vk::BufferSlot* frameMemorySlot = impl->bufferPool->get(impl->slots[index].frameMemory);
                commandListImpl->frameMemory = impl->slots[index].frameMemory;
                commandListImpl->frameMemoryData = static_cast<std::byte*>(frameMemorySlot->mapped);
                commandListImpl->frameMemoryCapacity = frameMemorySlot->size;
                commandListImpl->frameMemoryAddress = frameMemorySlot->address;

                if(impl->context->supportsTimestamps())
                {
                    VkQueryPoolCreateInfo queryPoolCI{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
                    queryPoolCI.queryType = VK_QUERY_TYPE_TIMESTAMP;
                    queryPoolCI.queryCount = Impl::k_maxQueries;

                    if(VkResult result = vkCreateQueryPool(impl->context->getDevice(), &queryPoolCI, nullptr, &commandListImpl->queryPool);
                        result != VK_SUCCESS)
                    {
                        VLX_WARN("Failed to create timestamp query pool, GPU timings are disabled: {}", vk::vkResultToString(result));
                        commandListImpl->queryPool = VK_NULL_HANDLE;
                    }
                    else
                    {
                        vkResetQueryPool(impl->context->getDevice(), commandListImpl->queryPool, 0, Impl::k_maxQueries);
                        commandListImpl->queryCapacity = Impl::k_maxQueries;
                        impl->queryResults.resize(Impl::k_maxQueries * 2);
                    }
                }

                auto commandList = std::make_unique<CommandList>(std::move(commandListImpl));

                impl->slots[index].commands = std::move(commandList);
            }

            return std::unique_ptr<CommandQueue>(new CommandQueue(std::move(impl)));
        }
        catch (const std::exception& ex)
        {
            VLX_ERROR("Failed to create command queue: {}", std::string(ex.what()));
            return nullptr;
        }
    }

    CommandQueue::CommandQueue(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    CommandQueue::~CommandQueue()
    {

    }

    CommandList& CommandQueue::begin()
    {
        m_impl->current = (m_impl->current + 1) % m_impl->slots.size();

        const auto waitStart = std::chrono::steady_clock::now();

        if(VkResult result = vkWaitForFences(m_impl->context->getDevice(), 1, &m_impl->slots[m_impl->current].fence,
        VK_TRUE, UINT64_MAX); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to wait on fences: {}", vk::vkResultToString(result));
        }
        else
            m_impl->slots[m_impl->current].runDeletions();

        m_impl->fenceWaitMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - waitStart).count();
        m_impl->pipelinePool->saveWhenQuiet();

        CommandList::Impl& commands = m_impl->slots[m_impl->current].commands->impl();
        commands.frameMemoryOffset = 0;
        commands.drawCalls = 0;
        commands.pipelineBinds = 0;
        commands.boundPipeline = CommandList::Impl::BoundPipeline::None;
        commands.rendering = false;

        m_impl->readTimestamps(commands);
        commands.queryCount = CommandList::Impl::k_firstZoneQuery;
        commands.zoneCount = 0;
        commands.zoneStack.clear();

        if(VkResult result = vkResetCommandPool(m_impl->context->getDevice(), m_impl->slots[m_impl->current].pool, 0); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to reset command pool: {}", vk::vkResultToString(result));
        }

        VkCommandBufferBeginInfo beginInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        beginInfo.pInheritanceInfo = nullptr;

        if (VkResult result = vkBeginCommandBuffer(m_impl->slots[m_impl->current].commandBuffer, &beginInfo); result != VK_SUCCESS)
        {
           VLX_ERROR("Failed to begin command buffer: {}", vk::vkResultToString(result));
        }

        if(commands.queryPool)
            vkCmdWriteTimestamp2(commands.commandBuffer, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, commands.queryPool, CommandList::Impl::k_frameBeginQuery);

        return *m_impl->slots[m_impl->current].commands;
    }

    bool CommandQueue::submit(CommandList& commands, Swapchain* presentTo)
    {
        if(presentTo)
        {
            vk::TextureSlot* slot = commands.impl().texturePool->get(presentTo->impl().getCurrentImage());

            if(!slot)
            {
                VLX_ERROR("Failed to get current swapchain image");
                return false;
            }

            VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_NONE;
            barrier.dstAccessMask = 0;
            barrier.oldLayout = slot->layout;
            barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = slot->image;
            barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

            VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dependency.imageMemoryBarrierCount = 1;
            dependency.pImageMemoryBarriers = &barrier;

            vkCmdPipelineBarrier2(m_impl->slots[m_impl->current].commandBuffer, &dependency);

            slot->layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        }

        CommandList::Impl& recording = commands.impl();

        if(!recording.zoneStack.empty())
        {
            VLX_WARN("{} GPU zone(s) were not ended before submit", recording.zoneStack.size());

            while(!recording.zoneStack.empty())
                commands.endGpuZone();
        }

        if(recording.queryPool)
            vkCmdWriteTimestamp2(recording.commandBuffer, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, recording.queryPool, CommandList::Impl::k_frameEndQuery);

        if(VkResult result = vkEndCommandBuffer(m_impl->slots[m_impl->current].commandBuffer);
            result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to end command buffer: {}", vk::vkResultToString(result));
            return false;
        }

        m_impl->uploader->flush();

        VkCommandBufferSubmitInfo commandBufferSI{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        commandBufferSI.deviceMask = 0;
        commandBufferSI.commandBuffer = m_impl->slots[m_impl->current].commandBuffer;

        VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

        VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

        VkSubmitInfo2 submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
        submitInfo.commandBufferInfoCount = 1;
        submitInfo.pCommandBufferInfos = &commandBufferSI;

        if(presentTo)
        {
            wait.semaphore = presentTo->impl().getCurrentImageReady();
            signal.semaphore = presentTo->impl().getCurrentRenderDone();

            submitInfo.waitSemaphoreInfoCount = 1;
            submitInfo.pWaitSemaphoreInfos = &wait;
            submitInfo.signalSemaphoreInfoCount = 1;
            submitInfo.pSignalSemaphoreInfos = &signal;
        }

        VkFence& fence = m_impl->slots[m_impl->current].fence;
        VkDevice device = m_impl->context->getDevice();

        if(VkResult result = vkResetFences(device, 1, &fence); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to reset fences: {}", vk::vkResultToString(result));
            return false;
        }

        if(VkResult result = vkQueueSubmit2(m_impl->context->getQueue(), 1, &submitInfo, fence);
            result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to submit: {}", vk::vkResultToString(result));

            vkDestroyFence(device, fence, nullptr);
            fence = VK_NULL_HANDLE;

            VkFenceCreateInfo fenceCI{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fenceCI.flags = VK_FENCE_CREATE_SIGNALED_BIT;

            if(VkResult fenceResult = vkCreateFence(device, &fenceCI, nullptr, &fence); fenceResult != VK_SUCCESS)
                VLX_ERROR("Failed to recreate fence: {}", vk::vkResultToString(fenceResult));

            return false;
        }

        std::vector<vk::Deletion>& waiting = m_impl->slots[m_impl->current].deletions;
        std::ranges::move(m_impl->deletions->take(), std::back_inserter(waiting));

        const CommandList::Impl& recorded = commands.impl();
        m_impl->frameMemoryPeak = std::max(m_impl->frameMemoryPeak, recorded.frameMemoryOffset);

        FrameStats& stats = m_impl->lastStats;
        stats.drawCalls = recorded.drawCalls;
        stats.pipelineBinds = recorded.pipelineBinds;
        stats.frameMemoryUsed = recorded.frameMemoryOffset;
        stats.frameMemoryPeak = m_impl->frameMemoryPeak;
        stats.frameMemoryCapacity = recorded.frameMemoryCapacity;
        stats.fenceWaitMs = m_impl->fenceWaitMs;

        stats.gpuTimingAvailable = recorded.queryPool != VK_NULL_HANDLE;
        stats.gpuFrameMs = recorded.finishedFrameMs;
        stats.gpuZones = recorded.finishedZones;

        return true;
    }

    const FrameStats& CommandQueue::getLastFrameStats() const
    {
        return m_impl->lastStats;
    }
} //namespace vlx::gpu