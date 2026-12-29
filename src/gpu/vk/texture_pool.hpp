#ifndef VLX_GPU_VK_TEXTURE_POOL_HPP
#define VLX_GPU_VK_TEXTURE_POOL_HPP

#include "vellumix/core/pool.hpp"
#include "context.hpp"
#include "background_memory.hpp"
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
        uint64_t uploadedBytes{0};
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
        TexturePool(Context& context, BindlessSet& bindless, Uploader& uploader, DeletionQueue& deletions, BackgroundMemory& memory);
        ~TexturePool();

        using Pool::get;
        using Pool::getCount;

        static VkImageCreateInfo makeImageInfo(const TextureInfo& info);
        bool isValid(const TextureInfo& info) const;

        TextureHandle create(const TextureInfo& info, const AllocatedImage& prepared = {});

        TextureHandle adopt(VkImage image, const TextureInfo& info);

        void destroy(TextureHandle handle);

        bool update(TextureHandle handle, const void* data, uint64_t dataSize);
        bool uploadNextPart(TextureHandle handle, const void* data, uint64_t maxBytes);
        uint64_t getMissingBytes(TextureHandle handle) const;

        bool createDefaultTexture();
        TextureHandle getDefaultTexture() const;

    private:
        bool upload(TextureSlot& slot, const TextureInfo& info);
        bool uploadPart(TextureSlot& slot, const void* data, uint64_t byteCount);

        Context& m_context;
        BindlessSet& m_bindless;
        Uploader& m_uploader;
        DeletionQueue& m_deletions;
        BackgroundMemory& m_memory;
        TextureHandle m_defaultTexture;
    };

} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_TEXTURE_POOL_HPP