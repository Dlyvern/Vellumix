#include "vellumix/gpu/device.hpp"
#include <memory>

#include "device_impl.hpp"
#include "vk/bindless_set.hpp"
#include "vk/buffer_pool.hpp"
#include "vk/dlss.hpp"
#include "vk/pipeline_pool.hpp"
#include "vk/vk_errors.hpp"
#include "vellumix/core/log.hpp"

namespace vlx::gpu
{
    Device::Device(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

    Device::~Device() = default;

    Device::Impl::~Impl()
    {
        vkDeviceWaitIdle(context->getDevice());
        deletions->run();
    }

    void Device::waitIdle()
    {
        m_impl->uploader->waitForAll();

        if(VkResult result = vkDeviceWaitIdle(m_impl->context->getDevice()); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to wait for device idle: {}", vk::vkResultToString(result));
            return;
        }

        m_impl->deletions->run();
        m_impl->backgroundMemory->waitForAll();
    }

    void Device::preparePipeline(const GraphicsPipelineDesc& desc, PipelinePriority priority)
    {
        m_impl->pipelinePool->prepare(desc, priority);
    }

    void Device::preparePipeline(const ComputePipelineDesc& desc, PipelinePriority priority)
    {
        m_impl->pipelinePool->prepare(desc, priority);
    }

    bool Device::isPipelineReady(const GraphicsPipelineDesc& desc)
    {
        return m_impl->pipelinePool->isReady(desc);
    }

    bool Device::isPipelineReady(const ComputePipelineDesc& desc)
    {
        return m_impl->pipelinePool->isReady(desc);
    }

    uint32_t Device::getWaitingPipelineCount() const
    {
        return m_impl->pipelinePool->getWaitingCount();
    }

    void Device::destroyPipelines(const Shader& shader)
    {
        m_impl->pipelinePool->destroyAll(shader);
    }

    uint32_t Device::getPipelineCoreLimit() const
    {
        return m_impl->pipelinePool->getCoreLimit();
    }

    void Device::setPipelineCoreLimit(uint32_t limit)
    {
        m_impl->pipelinePool->setCoreLimit(limit);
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
            heap.spare = budgets[i].statistics.blockBytes - budgets[i].statistics.allocationBytes;
            heap.size = properties->memoryHeaps[i].size;
            heap.deviceLocal = (properties->memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0;
            stats.heaps.push_back(heap);

            stats.allocationCount += budgets[i].statistics.allocationCount;
            stats.allocatedBytes += budgets[i].statistics.allocationBytes;
        }

        stats.freeingBytes = m_impl->backgroundMemory->getFreeingBytes();
        stats.textureCount = m_impl->texturePool->getCount();
        stats.bufferCount = m_impl->bufferPool->getCount();
        stats.pipelineCount = m_impl->pipelinePool->getCount();

        return stats;
    }

    void Device::reserveUploadRoom()
    {
        m_impl->uploader->reserveRoom();
    }

    uint64_t Device::getUploadRoom() const
    {
        return m_impl->uploader->getRoom();
    }

    const std::string& Device::getGpuName() const
    {
        return m_impl->context->getGpuName();
    }

    const std::vector<std::string>& Device::getGpuNames() const
    {
        return m_impl->context->getGpuNames();
    }

    std::unique_ptr<Device> Device::create(const DeviceDesc& desc)
    {
        vk::ContextDesc contextDesc;
        contextDesc.useValidation = desc.useValidation;
        contextDesc.gpuName = desc.gpuName;

        if(desc.useDlss)
            contextDesc.optionalDeviceExtensions = vk::getDlssExtensions();

        auto context = vk::Context::create(contextDesc);
        
        if (!context)
            return nullptr;

        auto uploader = vk::Uploader::create(*context);

        if(!uploader)
            return nullptr;

        auto bindlessSet = vk::BindlessSet::create(*context);

        if(!bindlessSet)
            return nullptr;

        auto deletions = std::make_unique<vk::DeletionQueue>();
        auto backgroundMemory = std::make_unique<vk::BackgroundMemory>(*context);
        auto texturePool = std::make_unique<vk::TexturePool>(*context, *bindlessSet, *uploader, *deletions, *backgroundMemory);

        if(!texturePool->createDefaultTexture())
            return nullptr;

        auto pipelinePool = std::make_unique<vk::PipelinePool>(*context, *bindlessSet, *deletions, desc.savedPipelines);
        auto bufferPool = std::make_unique<vk::BufferPool>(*context, *uploader, *deletions, *backgroundMemory);

        auto impl = std::make_unique<Impl>();
        impl->context = std::move(context);
        impl->uploader = std::move(uploader);
        impl->deletions = std::move(deletions);
        impl->backgroundMemory = std::move(backgroundMemory);
        impl->bindlessSet = std::move(bindlessSet);
        impl->texturePool = std::move(texturePool);
        impl->pipelinePool = std::move(pipelinePool);
        impl->bufferPool = std::move(bufferPool);

        return std::unique_ptr<Device>(new Device(std::move(impl)));
    }
} //namespace vlx::gpu