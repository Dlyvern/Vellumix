#ifndef VLX_GPU_VK_TEXTURE_POOL_HPP
#define VLX_GPU_VK_TEXTURE_POOL_HPP

#include "resources_pool.hpp"
#include "context.hpp"

#include "vellumix/gpu/texture.hpp"

#include "volk.h"
#include "vk_mem_alloc.h"

namespace vlx::gpu::vk
{
    struct TextureSlot
    {
        VkImage image{VK_NULL_HANDLE};
        VkImageView view{VK_NULL_HANDLE};
        VmaAllocation allocation{VK_NULL_HANDLE};   // null for swapchain images
        VkFormat format{VK_FORMAT_UNDEFINED};
        VkExtent2D extent{};
        VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
    };

    struct TextureInfo
    {
        VkFormat format{VK_FORMAT_UNDEFINED};
        VkExtent2D extent{};
        VkImageUsageFlags usage{0};
    };

    class TexturePool : private Pool<TextureSlot, TextureHandle>
    {
    public:
        explicit TexturePool(Context& context);
        ~TexturePool();

        using Pool::get;

        // Vulkan create, then add()
        TextureHandle create(const TextureInfo& info);

        TextureHandle adopt(VkImage image, const TextureInfo& info);

        // Vulkan destroy, then remove()
        void destroy(TextureHandle handle);

    private:
        Context& m_context;
    };

} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_TEXTURE_POOL_HPP