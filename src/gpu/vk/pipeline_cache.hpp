#ifndef VLX_GPU_VK_PIPELINE_CACHE_HPP
#define VLX_GPU_VK_PIPELINE_CACHE_HPP

#include "context.hpp"

#include "pipeline_file.hpp"

#include "volk.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>

namespace vlx::gpu::vk
{
    class PipelineCache
    {
    public:
        PipelineCache(const Context& context, const std::filesystem::path& folder);
        ~PipelineCache();
        PipelineCache(const PipelineCache&) = delete;
        PipelineCache& operator=(const PipelineCache&) = delete;

        VkPipelineCache get() const;
        void save();

    private:
        static GraphicsDriver getDriver(const Context& context);

        VkResult create(std::span<const std::byte> saved);

        const Context& m_context;
        std::optional<PipelineFile> m_file;
        VkPipelineCache m_cache{VK_NULL_HANDLE};
        size_t m_savedSize{0};
    };
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_PIPELINE_CACHE_HPP
