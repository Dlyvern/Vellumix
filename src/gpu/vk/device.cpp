#include "vellumix/gpu/device.hpp"
#include <memory>

#include "device_impl.hpp"
#include "vk/bindless_set.hpp"
#include "vk/buffer_pool.hpp"
#include "vk/pipeline_pool.hpp"
#include "vk/vk_errors.hpp"
#include "vellumix/core/log.hpp"

namespace vlx::gpu
{
    Device::Device(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

    Device::~Device() = default;

    Device::Impl::~Impl()
    {
        if(context)
            vkDeviceWaitIdle(context->getDevice());
    }

    void Device::waitIdle()
    {
        if(VkResult result = vkDeviceWaitIdle(m_impl->context->getDevice()); result != VK_SUCCESS)
            VLX_ERROR("Failed to wait for device idle: {}", vk::vkResultToString(result));
    }

    MemoryStats Device::getMemoryStats() const
    {
        MemoryStats stats;

        VmaAllocator allocator = m_impl->context->getAllocator();

        const VkPhysicalDeviceMemoryProperties* properties = nullptr;
        vmaGetMemoryProperties(allocator, &properties);

        VmaBudget budgets[VK_MAX_MEMORY_HEAPS]{};
        vmaGetHeapBudgets(allocator, budgets);

        stats.heaps.reserve(properties->memoryHeapCount);
        stats.hasBudget = m_impl->context->hasMemoryBudget();

        for(uint32_t i = 0; i < properties->memoryHeapCount; ++i)
        {
            MemoryHeapStats heap;
            heap.budget = budgets[i].budget;
            heap.usage = budgets[i].usage;
            heap.size = properties->memoryHeaps[i].size;
            heap.deviceLocal = (properties->memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0;
            stats.heaps.push_back(heap);

            stats.allocationCount += budgets[i].statistics.allocationCount;
            stats.allocatedBytes += budgets[i].statistics.allocationBytes;
        }

        stats.textureCount = m_impl->texturePool->getCount();
        stats.bufferCount = m_impl->bufferPool->getCount();
        stats.pipelineCount = m_impl->pipelinePool->getCount();

        return stats;
    }

    std::unique_ptr<Device> Device::create(const DeviceDesc& desc)
    {
        vk::ContextDesc contextDesc;
        contextDesc.useValidation = desc.useValidation;

        auto context = vk::Context::create(contextDesc);
        
        if (!context)
            return nullptr;

        auto uploader = vk::Uploader::create(*context);

        if(!uploader)
            return nullptr;

        auto bindlessSet = vk::BindlessSet::create(*context);

        if(!bindlessSet)
            return nullptr;

        auto texturePool = std::make_unique<vk::TexturePool>(*context, *bindlessSet, *uploader);

        if(!texturePool->createDefaultTexture())
            return nullptr;

        auto pipelinePool = std::make_unique<vk::PipelinePool>(*context, *bindlessSet);
        auto bufferPool = std::make_unique<vk::BufferPool>(*context, *uploader);

        auto impl = std::make_unique<Impl>();
        impl->context = std::move(context);
        impl->uploader = std::move(uploader);
        impl->bindlessSet = std::move(bindlessSet);
        impl->texturePool = std::move(texturePool);
        impl->pipelinePool = std::move(pipelinePool);
        impl->bufferPool = std::move(bufferPool);

        return std::unique_ptr<Device>(new Device(std::move(impl)));
    }
} //namespace vlx::gpu