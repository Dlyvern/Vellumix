#ifndef VLX_GPU_VK_BACKGROUND_MEMORY_HPP
#define VLX_GPU_VK_BACKGROUND_MEMORY_HPP

#include "context.hpp"

#include "vellumix/core/thread_pool.hpp"

#include "volk.h"
#include "vk_mem_alloc.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace vlx::gpu::vk
{
    struct AllocatedImage
    {
        VkImage image{VK_NULL_HANDLE};
        VmaAllocation allocation{VK_NULL_HANDLE};
    };

    struct AllocatedBuffer
    {
        VkBuffer buffer{VK_NULL_HANDLE};
        VmaAllocation allocation{VK_NULL_HANDLE};
    };

    class BackgroundMemory
    {
    public:
        explicit BackgroundMemory(Context& context);
        ~BackgroundMemory();
        BackgroundMemory(const BackgroundMemory&) = delete;
        BackgroundMemory& operator=(const BackgroundMemory&) = delete;

        AllocatedImage createImage(const VkImageCreateInfo& info) const;
        AllocatedBuffer createBuffer(const VkBufferCreateInfo& info) const;

        void announceDestroy(VmaAllocation allocation);
        void destroy(const AllocatedImage& image, VkImageView view);
        void destroy(const AllocatedBuffer& buffer);
        void waitForAll();

        uint64_t getFreeingBytes() const;

    private:
        struct SizeClass
        {
            VkDeviceSize largestSize;
            VkDeviceSize blockSize;
        };

        static constexpr VkDeviceSize k_megabyte = 1024 * 1024;
        static constexpr std::array<SizeClass, 3> k_sizeClasses{{{1 * k_megabyte, 16 * k_megabyte}, {4 * k_megabyte, 33 * k_megabyte}, {16 * k_megabyte, 66 * k_megabyte}}};

        using Pools = std::array<VmaPool, k_sizeClasses.size()>;

        Pools createPools(uint32_t memoryType) const;
        void destroyPools(const Pools& pools) const;
        static VmaAllocationCreateInfo choosePlace(const Pools& pools, VkDeviceSize size);
        uint64_t getSize(VmaAllocation allocation) const;

        Context& m_context;
        Pools m_images{};
        Pools m_buffers{};
        std::atomic<uint64_t> m_freeingBytes{0};
        core::ThreadPool m_thread{1};
    };
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_BACKGROUND_MEMORY_HPP
