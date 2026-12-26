#include "texture_pool.hpp"

#include "vellumix/core/log.hpp"
#include "vk/context.hpp"
#include "vk_errors.hpp"
#include "vk_format.hpp"
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <bit>
#include <optional>

namespace vlx::gpu::vk
{
    TexturePool::TexturePool(Context& context, BindlessSet& bindless, Uploader& uploader, DeletionQueue& deletions) : m_context(context), m_bindless(bindless), m_uploader(uploader), m_deletions(deletions)
    {

    }

    bool TexturePool::createDefaultTexture()
    {
        constexpr uint32_t k_size = 16;
        constexpr uint32_t k_magenta = 0xFFFF00FF; // bytes in memory: R=FF G=00 B=FF A=FF
        constexpr uint32_t k_black = 0xFF000000;

        uint32_t pixels[k_size * k_size];

        for(uint32_t y = 0; y < k_size; ++y)
            for(uint32_t x = 0; x < k_size; ++x)
                pixels[y * k_size + x] = ((x / 4 + y / 4) % 2) ? k_magenta : k_black; // 4x4 pixel squares

        TextureInfo info;
        info.format = VK_FORMAT_R8G8B8A8_SRGB;
        info.extent = {k_size, k_size};
        info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        info.data = pixels;
        info.dataSize = sizeof(pixels);

        m_defaultTexture = create(info);

        auto* slot = get(m_defaultTexture);

        if(!slot)
        {
            VLX_ERROR("Failed to create default texture");
            return false;
        }

        m_bindless.fill(slot->view);
        return true;
    }

    TextureHandle TexturePool::getDefaultTexture() const
    {
        return m_defaultTexture;
    }

    TextureHandle TexturePool::create(const TextureInfo& info)
    {
        if(info.extent.height == 0 || info.extent.width == 0)
        {
            VLX_ERROR("Invalid size to create texture");
            return {};
        }

        if(std::max(info.extent.width, info.extent.height) > m_context.getMaxTextureSize())
        {
            VLX_ERROR("Texture of {}x{} is larger than this GPU supports (max {})", info.extent.width, info.extent.height, m_context.getMaxTextureSize());
            return {};
        }

        if(info.format == VK_FORMAT_UNDEFINED)
        {
            VLX_ERROR("Invalid format for texture");
            return {};
        }

        const uint32_t maxMipLevels = std::bit_width(std::max(info.extent.width, info.extent.height));

        if(info.mipLevels == 0 || info.mipLevels > maxMipLevels)
        {
            VLX_ERROR("Invalid mip level count {} for {}x{} texture", info.mipLevels, info.extent.width, info.extent.height);
            return {};
        }

        if(info.data && info.dataSize == 0)
        {
            VLX_ERROR("Texture has data but dataSize is 0");
            return {};
        }

        TextureSlot textureSlot{};
        textureSlot.extent = info.extent;
        textureSlot.format = info.format;
        textureSlot.mipLevels = info.mipLevels;

        VkImageCreateInfo imageCI{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        imageCI.extent = {info.extent.width, info.extent.height, 1};
        imageCI.usage = info.usage;
        imageCI.format = info.format;
        imageCI.imageType = VK_IMAGE_TYPE_2D;
        imageCI.mipLevels = info.mipLevels;
        imageCI.arrayLayers = 1;
        imageCI.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageCI.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageCI.samples = VK_SAMPLE_COUNT_1_BIT;
        imageCI.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo allocInfo = {};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;

        if(VkResult result = vmaCreateImage(m_context.getAllocator(), &imageCI, &allocInfo, &textureSlot.image, &textureSlot.allocation, nullptr); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create image {}", vkResultToString(result));
            return {};
        }

        const VkImageAspectFlags aspect = info.format == VK_FORMAT_D32_SFLOAT
                                              ? VK_IMAGE_ASPECT_DEPTH_BIT
                                              : VK_IMAGE_ASPECT_COLOR_BIT;

        VkImageViewCreateInfo imageViewCI{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        imageViewCI.image = textureSlot.image;
        imageViewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
        imageViewCI.format = textureSlot.format;
        imageViewCI.subresourceRange = {aspect, 0, info.mipLevels, 0, 1};

        if (VkResult result = vkCreateImageView(m_context.getDevice(), &imageViewCI, nullptr, &textureSlot.view); result != VK_SUCCESS)
        {
            if(textureSlot.allocation && textureSlot.image)
                vmaDestroyImage(m_context.getAllocator(), textureSlot.image, textureSlot.allocation);

            VLX_ERROR("Failed to create image view {}", vkResultToString(result));

            return {};
        }

        if(info.data && !upload(textureSlot, info))
        {
            vkDestroyImageView(m_context.getDevice(), textureSlot.view, nullptr);
            vmaDestroyImage(m_context.getAllocator(), textureSlot.image, textureSlot.allocation);
            return {};
        }

        TextureHandle handle = add(textureSlot);

        if(info.usage & VK_IMAGE_USAGE_SAMPLED_BIT)
        {
            if(handle.index >= BindlessSet::k_maxTextures)
            {
                VLX_ERROR("Too many sampled textures (max {})", BindlessSet::k_maxTextures);
                destroy(handle);
                return {};
            }

            get(handle)->sampled = true;
            m_bindless.setTexture(handle.index, textureSlot.view);

            if(info.usage & VK_IMAGE_USAGE_STORAGE_BIT)
                m_bindless.setImage(handle.index, textureSlot.view);
        }

        return handle;
    }
    
    TextureHandle TexturePool::adopt(VkImage image, const TextureInfo& info)
    {
        TextureSlot slot;
        slot.image = image;
        slot.format = info.format;
        slot.extent = info.extent;

        const VkImageAspectFlags aspect = info.format == VK_FORMAT_D32_SFLOAT
                                              ? VK_IMAGE_ASPECT_DEPTH_BIT
                                              : VK_IMAGE_ASPECT_COLOR_BIT;

        VkImageViewCreateInfo viewCI{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        viewCI.image = image;
        viewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewCI.format = info.format;
        viewCI.subresourceRange = {aspect, 0, 1, 0, 1};

        if (VkResult result = vkCreateImageView(m_context.getDevice(), &viewCI, nullptr, &slot.view); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create image view {}", vkResultToString(result));
            return {};
        }

        return add(slot);
    }

    void TexturePool::destroy(TextureHandle handle)
    {
        const std::optional<TextureSlot> slot = detach(handle);

        if(!slot)
            return;

        if(!slot->allocation)
        {
            vkDestroyImageView(m_context.getDevice(), slot->view, nullptr);
            reuse(handle.index);
            return;
        }

        m_deletions.add([this, slot = *slot, index = handle.index]
        {
            const TextureSlot* defaultTexture = get(m_defaultTexture);

            if(slot.sampled && defaultTexture)
                m_bindless.setTexture(index, defaultTexture->view);

            vkDestroyImageView(m_context.getDevice(), slot.view, nullptr);
            vmaDestroyImage(m_context.getAllocator(), slot.image, slot.allocation);
            reuse(index);
        });
    }

    bool TexturePool::update(TextureHandle handle, const void* data, uint64_t dataSize)
    {
        auto* slot = get(handle);

        if(!slot)
        {
            VLX_ERROR("Failed to find texture to update");
            return false;
        }

        if(!slot->sampled)
        {
            VLX_ERROR("Only sampled textures can be updated");
            return false;
        }

        TextureInfo info;
        info.format = slot->format;
        info.extent = slot->extent;
        info.mipLevels = slot->mipLevels;
        info.data = data;
        info.dataSize = dataSize;

        return upload(*slot, info);
    }

    TexturePool::~TexturePool()
    {
        forEach([this](TextureSlot& slot)
        {
            if (slot.view)
                vkDestroyImageView(m_context.getDevice(), slot.view, nullptr);

            if (slot.allocation)
                vmaDestroyImage(m_context.getAllocator(), slot.image, slot.allocation);
        });
    }

    bool TexturePool::upload(TextureSlot& slot, const TextureInfo& info)
    {
        if(info.dataSize < getTextureSize(info.format, info.extent, info.mipLevels))
        {
            VLX_ERROR("Not enough data for a {}x{} texture", info.extent.width, info.extent.height);
            return false;
        }

        TextureUpload textureUpload;
        textureUpload.image = slot.image;
        textureUpload.format = info.format;
        textureUpload.extent = info.extent;
        textureUpload.mipLevels = info.mipLevels;
        textureUpload.layout = slot.layout;
        textureUpload.data = info.data;

        if(!m_uploader.uploadTexture(textureUpload))
            return false;

        slot.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        return true;
    }
} //namespace vlx::gpu::vk
