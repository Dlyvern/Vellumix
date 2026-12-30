#include "background_memory.hpp"

#include "vk_errors.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cstddef>

namespace vlx::gpu::vk
{
    BackgroundMemory::BackgroundMemory(Context& context) : m_context(context)
    {
        VmaAllocationCreateInfo allocationCI{};
        allocationCI.usage = VMA_MEMORY_USAGE_AUTO;

        VkImageCreateInfo imageCI{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        imageCI.extent = {4, 4, 1};
        imageCI.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        imageCI.format = VK_FORMAT_R8G8B8A8_UNORM;
        imageCI.imageType = VK_IMAGE_TYPE_2D;
        imageCI.mipLevels = 1;
        imageCI.arrayLayers = 1;
        imageCI.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageCI.samples = VK_SAMPLE_COUNT_1_BIT;

        VkBufferCreateInfo bufferCI{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bufferCI.size = 4;
        bufferCI.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

        uint32_t imageType = 0;
        uint32_t bufferType = 0;

        if(vmaFindMemoryTypeIndexForImageInfo(m_context.getAllocator(), &imageCI, &allocationCI, &imageType) == VK_SUCCESS)
            m_images = createPools(imageType);

        if(vmaFindMemoryTypeIndexForBufferInfo(m_context.getAllocator(), &bufferCI, &allocationCI, &bufferType) == VK_SUCCESS)
            m_buffers = m_images != Pools{} && bufferType == imageType ? m_images : createPools(bufferType);
    }

    BackgroundMemory::~BackgroundMemory()
    {
        waitForAll();

        if(m_buffers != m_images)
            destroyPools(m_buffers);

        destroyPools(m_images);
    }

    BackgroundMemory::Pools BackgroundMemory::createPools(uint32_t memoryType) const
    {
        Pools pools{};

        for(size_t i = 0; i < pools.size(); ++i)
        {
            VmaPoolCreateInfo poolCI{};
            poolCI.memoryTypeIndex = memoryType;
            poolCI.blockSize = k_sizeClasses[i].blockSize;

            if(VkResult result = vmaCreatePool(m_context.getAllocator(), &poolCI, &pools[i]); result != VK_SUCCESS)
            {
                VLX_WARN("Failed to create a memory pool, loading may stutter: {}", vkResultToString(result));
                pools[i] = VK_NULL_HANDLE;
            }
        }

        return pools;
    }

    void BackgroundMemory::destroyPools(const Pools& pools) const
    {
        for(const VmaPool pool : pools)
        {
            if(pool)
                vmaDestroyPool(m_context.getAllocator(), pool);
        }
    }

    VmaAllocationCreateInfo BackgroundMemory::choosePlace(const Pools& pools, VkDeviceSize size)
    {
        VmaAllocationCreateInfo allocationCI{};
        allocationCI.usage = VMA_MEMORY_USAGE_AUTO;

        const auto sizeClass = std::ranges::find_if(k_sizeClasses, [size](const SizeClass& candidate) { return size < candidate.largestSize; });

        if(sizeClass == k_sizeClasses.end())
            allocationCI.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
        else
            allocationCI.pool = pools[static_cast<size_t>(sizeClass - k_sizeClasses.begin())];

        return allocationCI;
    }

    AllocatedImage BackgroundMemory::createImage(const VkImageCreateInfo& info) const
    {
        VkDeviceImageMemoryRequirements requirementsInfo{VK_STRUCTURE_TYPE_DEVICE_IMAGE_MEMORY_REQUIREMENTS};
        requirementsInfo.pCreateInfo = &info;

        VkMemoryRequirements2 requirements{VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
        vkGetDeviceImageMemoryRequirements(m_context.getDevice(), &requirementsInfo, &requirements);

        VmaAllocationCreateInfo allocationCI = choosePlace(m_images, requirements.memoryRequirements.size);

        AllocatedImage image;
        VkResult result = vmaCreateImage(m_context.getAllocator(), &info, &allocationCI, &image.image, &image.allocation, nullptr);

        if(result != VK_SUCCESS)
        {
            allocationCI.pool = VK_NULL_HANDLE;
            allocationCI.flags = 0;
            result = vmaCreateImage(m_context.getAllocator(), &info, &allocationCI, &image.image, &image.allocation, nullptr);
        }

        if(result == VK_SUCCESS)
            return image;

        VLX_ERROR("Failed to create image {}", vkResultToString(result));
        return {};
    }

    AllocatedBuffer BackgroundMemory::createBuffer(const VkBufferCreateInfo& info) const
    {
        VmaAllocationCreateInfo allocationCI = choosePlace(m_buffers, info.size);

        AllocatedBuffer buffer;
        VkResult result = vmaCreateBuffer(m_context.getAllocator(), &info, &allocationCI, &buffer.buffer, &buffer.allocation, nullptr);

        if(result != VK_SUCCESS)
        {
            allocationCI.pool = VK_NULL_HANDLE;
            allocationCI.flags = 0;
            result = vmaCreateBuffer(m_context.getAllocator(), &info, &allocationCI, &buffer.buffer, &buffer.allocation, nullptr);
        }

        if(result == VK_SUCCESS)
            return buffer;

        VLX_ERROR("Failed to create buffer: {}", vkResultToString(result));
        return {};
    }

    void BackgroundMemory::announceDestroy(VmaAllocation allocation)
    {
        m_freeingBytes += getSize(allocation);
    }

    void BackgroundMemory::destroy(const AllocatedImage& image, VkImageView view)
    {
        m_thread.submit([this, image, view]
        {
            const uint64_t size = getSize(image.allocation);

            vkDestroyImageView(m_context.getDevice(), view, nullptr);
            vmaDestroyImage(m_context.getAllocator(), image.image, image.allocation);
            m_freeingBytes -= size;
        });
    }

    void BackgroundMemory::destroy(const AllocatedBuffer& buffer)
    {
        m_thread.submit([this, buffer]
        {
            const uint64_t size = getSize(buffer.allocation);

            vmaDestroyBuffer(m_context.getAllocator(), buffer.buffer, buffer.allocation);
            m_freeingBytes -= size;
        });
    }

    void BackgroundMemory::waitForAll()
    {
        m_thread.submit([] {}).wait();
    }

    uint64_t BackgroundMemory::getFreeingBytes() const
    {
        return m_freeingBytes;
    }

    uint64_t BackgroundMemory::getSize(VmaAllocation allocation) const
    {
        VmaAllocationInfo info{};
        vmaGetAllocationInfo(m_context.getAllocator(), allocation, &info);
        return info.size;
    }
} //namespace vlx::gpu::vk
