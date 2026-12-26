#include "buffer_pool.hpp"

#include "vellumix/core/log.hpp"
#include "vk/context.hpp"
#include "vk_usage.hpp"
#include "vk_errors.hpp"

namespace vlx::gpu::vk
{
    BufferPool::BufferPool(Context& context, Uploader& uploader) : m_context(context), m_uploader(uploader)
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
        bufferInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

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

        if(!readback)
        {
            bufferInfo.usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            allocInfo.flags |= VMA_ALLOCATION_CREATE_HOST_ACCESS_ALLOW_TRANSFER_INSTEAD_BIT;
        }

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

        if(bufferInfo.usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)
        {
            VkBufferDeviceAddressInfo addressInfo{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
            addressInfo.buffer = bufferSlot.buffer;
            bufferSlot.address = vkGetBufferDeviceAddress(m_context.getDevice(), &addressInfo);
        }

        if(desc.data && !fill(bufferSlot, 0, desc.data, desc.size))
        {
            vmaDestroyBuffer(m_context.getAllocator(), bufferSlot.buffer, bufferSlot.allocation);
            return {};
        }

        return add(bufferSlot);
    }

    bool BufferPool::write(BufferHandle handle, uint64_t offset, const void* data, uint64_t size)
    {
        BufferSlot* slot = get(handle);

        if(!slot || !data || size == 0 || offset > slot->size || size > slot->size - offset)
        {
            VLX_ERROR("Writing {} bytes at {} does not fit into the buffer", size, offset);
            return false;
        }

        return fill(*slot, offset, data, size);
    }

    bool BufferPool::fill(BufferSlot& slot, uint64_t offset, const void* data, uint64_t size)
    {
        VkMemoryPropertyFlags memory{0};
        vmaGetAllocationMemoryProperties(m_context.getAllocator(), slot.allocation, &memory);

        if(!(memory & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
        {
            const UploadTicket ticket = m_uploader.uploadBuffer(slot.buffer, offset, data, size);

            if(ticket == 0)
                return false;

            slot.upload = ticket;
            slot.state.reset();
            return true;
        }

        if(VkResult result = vmaCopyMemoryToAllocation(m_context.getAllocator(), data, slot.allocation, offset, size); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to copy data to buffer: {}", vkResultToString(result));
            return false;
        }

        return true;
    }

    void BufferPool::destroy(BufferHandle handle)
    {
        auto slot = get(handle);

        if(!slot)
            return;

        m_uploader.wait(slot->upload);
        vkDeviceWaitIdle(m_context.getDevice());

        if(slot->buffer && slot->allocation)
            vmaDestroyBuffer(m_context.getAllocator(), slot->buffer, slot->allocation);

        remove(handle);
    }
} //namespace vlx::gpu::vk