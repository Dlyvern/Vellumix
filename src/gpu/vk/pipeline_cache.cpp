#include "pipeline_cache.hpp"

#include "vk_errors.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <iterator>
#include <vector>

namespace vlx::gpu::vk
{
    PipelineCache::PipelineCache(const Context& context, const std::filesystem::path& folder) : m_context(context)
    {
        if(folder.empty())
            return;

        m_file.emplace(folder, getDriver(context));

        const std::vector<std::byte> saved = m_file->read();

        if(create(saved) == VK_SUCCESS)
        {
            m_savedSize = saved.size();
            return;
        }

        if(VkResult result = create({}); result != VK_SUCCESS)
            VLX_WARN("Failed to create the pipeline cache, pipelines are not saved: {}", vkResultToString(result));
    }

    PipelineCache::~PipelineCache()
    {
        vkDestroyPipelineCache(m_context.getDevice(), m_cache, nullptr);
    }

    VkPipelineCache PipelineCache::get() const
    {
        return m_cache;
    }

    void PipelineCache::save()
    {
        if(!m_cache)
            return;

        size_t size{0};

        if(vkGetPipelineCacheData(m_context.getDevice(), m_cache, &size, nullptr) != VK_SUCCESS || size == m_savedSize)
            return;

        std::vector<std::byte> data(size);

        if(vkGetPipelineCacheData(m_context.getDevice(), m_cache, &size, data.data()) != VK_SUCCESS)
            return;

        data.resize(size);

        if(m_file->write(data))
            m_savedSize = size;
    }

    VkResult PipelineCache::create(std::span<const std::byte> saved)
    {
        VkPipelineCacheCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        info.initialDataSize = saved.size();
        info.pInitialData = saved.data();

        return vkCreatePipelineCache(m_context.getDevice(), &info, nullptr, &m_cache);
    }

    GraphicsDriver PipelineCache::getDriver(const Context& context)
    {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(context.getPhysicalDevice(), &properties);

        GraphicsDriver driver{.vendor = properties.vendorID, .card = properties.deviceID, .version = properties.driverVersion};
        std::ranges::copy(properties.pipelineCacheUUID, driver.cacheId.begin());
        return driver;
    }
} //namespace vlx::gpu::vk
