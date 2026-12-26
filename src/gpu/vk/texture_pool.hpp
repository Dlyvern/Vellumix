#ifndef VLX_GPU_VK_TEXTURE_POOL_HPP
#define VLX_GPU_VK_TEXTURE_POOL_HPP

#include "vellumix/core/pool.hpp"
#include "context.hpp"
#include "bindless_set.hpp"
#include "deletion_queue.hpp"
#include "uploader.hpp"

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
        uint32_t mipLevels{1};
        VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
        bool sampled{false};
    };

    struct TextureInfo
    {
        VkFormat format{VK_FORMAT_UNDEFINED};
        VkExtent2D extent{};
        VkImageUsageFlags usage{0};
        uint32_t mipLevels{1};
        const void* data{nullptr}; // null = no upload (render targets)
        uint64_t dataSize{0};
    };

    class TexturePool : private core::Pool<TextureSlot, TextureHandle>
    {
    public:
        TexturePool(Context& context, BindlessSet& bindless, Uploader& uploader, DeletionQueue& deletions);
        ~TexturePool();

        using Pool::get;
        using Pool::getCount;

        TextureHandle create(const TextureInfo& info);

        TextureHandle adopt(VkImage image, const TextureInfo& info);

        void destroy(TextureHandle handle);

        bool update(TextureHandle handle, const void* data, uint64_t dataSize);

        bool createDefaultTexture();
        TextureHandle getDefaultTexture() const;

    private:
        bool upload(TextureSlot& slot, const TextureInfo& info);

        Context& m_context;
        BindlessSet& m_bindless;
        Uploader& m_uploader;
        DeletionQueue& m_deletions;
        TextureHandle m_defaultTexture;
    };

} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_TEXTURE_POOL_HPP