#include "buffer_pool.hpp"

#include "vellumix/core/log.hpp"
#include "vk/context.hpp"
#include "vk_usage.hpp"
#include "vk_errors.hpp"

namespace vlx::gpu::vk
{
    BufferPool::BufferPool(Context& context) : m_context(context)
    {
        
    }

    BufferPool::~BufferPool()
    {
        vkDeviceWaitIdle(m_context.getDevice());
        
        forEach([this](BufferSlot& slot)
        {
            if (slot.buffer && slot.allocation)
                vmaDestroyBuffer(m_context.getAllocator(), slot.buffer, slot.allocation);
        });
    }

    BufferHandle BufferPool::createMapped(uint64_t size)
    {
        if(size <= 0)
        {
            VLX_ERROR("Buffer size is 0, rejecting it");
            return {};
        }

        BufferSlot bufferSlot{};

        VkBufferCreateInfo bufferInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bufferInfo.size = size;
        bufferInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo allocationInfo{};

        if(VkResult result = vmaCreateBuffer(m_context.getAllocator(), &bufferInfo, &allocInfo, &bufferSlot.buffer, &bufferSlot.allocation, &allocationInfo); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create buffer: {}", vkResultToString(result));
            return {};
        }

        if(!allocationInfo.pMappedData)
        {
            VLX_ERROR("Mapped buffer has no mapped pointer");
            vmaDestroyBuffer(m_context.getAllocator(), bufferSlot.buffer, bufferSlot.allocation);
            return {};
        }

        bufferSlot.mapped = allocationInfo.pMappedData;

        VkBufferDeviceAddressInfo addressInfo{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
        addressInfo.buffer = bufferSlot.buffer;
        bufferSlot.address = vkGetBufferDeviceAddress(m_context.getDevice(), &addressInfo);

        bufferSlot.size = size;

        return add(bufferSlot);
    }

    BufferHandle BufferPool::create(const BufferDesc& desc)
    {
        if(desc.size <= 0)
        {
            VLX_ERROR("Buffer size is 0, rejecting it");
            return {};
        }

        BufferSlot bufferSlot{};

        VkBufferCreateInfo bufferInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bufferInfo.size = desc.size;
        bufferInfo.usage = toVkBufferUsage(desc.usage);

        const bool readback = desc.usage == BufferUsage::Readback;

        VmaAllocationCreateInfo allocInfo = {};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocInfo.flags = readback ? VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT : VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;

        VmaAllocationInfo allocationInfo{};

        if(VkResult result = vmaCreateBuffer(m_context.getAllocator(), &bufferInfo, &allocInfo, &bufferSlot.buffer, &bufferSlot.allocation, &allocationInfo); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create buffer: {}", vkResultToString(result));
            return {};
        }

        bufferSlot.size = desc.size;

        if(readback)
        {
            if(!allocationInfo.pMappedData)
            {
                VLX_ERROR("Readback buffer has no mapped pointer");
                vmaDestroyBuffer(m_context.getAllocator(), bufferSlot.buffer, bufferSlot.allocation);
                return {};
            }

            bufferSlot.mapped = allocationInfo.pMappedData;
        }

        if(desc.data)
        {
            if(VkResult result = vmaCopyMemoryToAllocation(m_context.getAllocator(), desc.data, bufferSlot.allocation, 0, desc.size); result != VK_SUCCESS)
            {
                VLX_ERROR("Failed to copy data to buffer: {}", vkResultToString(result));

                if (bufferSlot.buffer && bufferSlot.allocation)
                    vmaDestroyBuffer(m_context.getAllocator(), bufferSlot.buffer, bufferSlot.allocation);

                return {};
            }
        }

        return add(bufferSlot);
    }

    void BufferPool::destroy(BufferHandle handle)
    {
        auto slot = get(handle);

        if(!slot)
            return;

        vkDeviceWaitIdle(m_context.getDevice());

        if(slot->buffer && slot->allocation)
            vmaDestroyBuffer(m_context.getAllocator(), slot->buffer, slot->allocation);

        remove(handle);
    }
} //namespace vlx::gpu::vk