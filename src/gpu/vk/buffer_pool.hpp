#ifndef VLX_GPU_VK_BUFFER_POOL_HPP
#define VLX_GPU_VK_BUFFER_POOL_HPP

#include "vellumix/core/pool.hpp"
#include "context.hpp"

#include "vellumix/gpu/buffer.hpp"

#include "volk.h"
#include "vk_mem_alloc.h"

namespace vlx::gpu::vk
{
    struct BufferSlot
    {
        VkBuffer buffer{VK_NULL_HANDLE};
        VmaAllocation allocation{VK_NULL_HANDLE};
        VkDeviceAddress address{0};
        uint64_t size{0};
        void* mapped{nullptr};
    };

    class BufferPool : private core::Pool<BufferSlot, BufferHandle>
    {
    public:
        explicit BufferPool(Context& context);
        ~BufferPool();

        using Pool::get;
        using Pool::getCount;

        BufferHandle create(const BufferDesc& desc);
        BufferHandle createMapped(uint64_t size);

        void destroy(BufferHandle handle);

    private:
        Context& m_context;
    };

} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_BUFFER_POOL_HPP