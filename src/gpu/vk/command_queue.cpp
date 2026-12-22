#include "vellumix/gpu/command_queue.hpp"

#include "context.hpp"
#include "device_impl.hpp"
#include "command_list_impl.hpp"
#include "swapchain_impl.hpp"
#include "vk_errors.hpp"
#include "vellumix/core/log.hpp"
#include <array>
#include <stdexcept>

namespace vlx::gpu
{
    struct FrameSlot
    {
        VkCommandPool pool{VK_NULL_HANDLE};
        VkCommandBuffer commandBuffer{VK_NULL_HANDLE};
        VkFence fence{VK_NULL_HANDLE};
        std::unique_ptr<CommandList> commands;
    };

    struct CommandQueue::Impl
    {
        vk::Context* context{nullptr};
        std::array<FrameSlot, 2> slots;
        uint32_t current{0};

        ~Impl()
        {
            clear();
        }

        void clear()
        {
            if(!context)
                return;

            vkDeviceWaitIdle(context->getDevice());

            for(int index = 0; index < slots.size(); ++index)
            {
                if(slots[index].pool)
                    vkDestroyCommandPool(context->getDevice(), slots[index].pool, nullptr);

                if(slots[index].fence)
                    vkDestroyFence(context->getDevice(), slots[index].fence, nullptr);
                    
            }
        }
    };

    std::unique_ptr<CommandQueue> CommandQueue::create(Device& device)
    {
        auto impl = std::make_unique<Impl>();
        impl->context = device.impl().context.get();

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

                auto commandListImpl = std::make_unique<CommandList::Impl>();
                commandListImpl->commandBuffer = impl->slots[index].commandBuffer;
                commandListImpl->texturePool = device.impl().texturePool.get();
                commandListImpl->pipelinePool =
                    device.impl().pipelinePool.get();
                commandListImpl->bufferPool = device.impl().bufferPool.get();
                commandListImpl->bindlessSet = device.impl().bindlessSet.get();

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

        if(VkResult result = vkWaitForFences(m_impl->context->getDevice(), 1, &m_impl->slots[m_impl->current].fence,
        VK_TRUE, UINT64_MAX); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to wait on fences: {}", vk::vkResultToString(result));
        }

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

        return *m_impl->slots[m_impl->current].commands;
    }

    void CommandQueue::submit(CommandList& commands, Swapchain* presentTo)
    {
        if(presentTo)
        {
            vk::TextureSlot* slot = commands.impl().texturePool->get(presentTo->impl().getCurrentImage());

            if(!slot)
            {
                VLX_ERROR("Failed to get current swapchain image");
                return;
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

        if(VkResult result = vkEndCommandBuffer(m_impl->slots[m_impl->current].commandBuffer);
            result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to end command buffer: {}", vk::vkResultToString(result));
        }

        if(VkResult result = vkResetFences(m_impl->context->getDevice(), 1, &m_impl->slots[m_impl->current].fence); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to reset fences: {}", vk::vkResultToString(result));
        }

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

        if(VkResult result = vkQueueSubmit2(m_impl->context->getQueue(), 1, &submitInfo, m_impl->slots[m_impl->current].fence);
            result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to submit: {}", vk::vkResultToString(result));
        }

    }
} //namespace vlx::gpu