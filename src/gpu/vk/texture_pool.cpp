#include "texture_pool.hpp"

#include "vellumix/core/log.hpp"
#include "vk_errors.hpp"

namespace vlx::gpu::vk
{
    TexturePool::TexturePool(Context& context) : m_context(context)
    {

    }

    TextureHandle TexturePool::create(const TextureInfo& info)
    {
        TextureSlot textureSlot{};
        textureSlot.extent = info.extent;
        textureSlot.format = info.format;

        VkImageCreateInfo imageCI{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        imageCI.extent = {info.extent.width, info.extent.height, 1};
        imageCI.usage = info.usage;
        imageCI.format = info.format;
        imageCI.imageType = VK_IMAGE_TYPE_2D;
        imageCI.mipLevels = 1;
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

        VkImageViewCreateInfo imageViewCI{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        imageViewCI.image = textureSlot.image;
        imageViewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
        imageViewCI.format = textureSlot.format;
        imageViewCI.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        
        if (VkResult result = vkCreateImageView(m_context.getDevice(), &imageViewCI, nullptr, &textureSlot.view); result != VK_SUCCESS)
        {
            if(textureSlot.allocation && textureSlot.image)
                vmaDestroyImage(m_context.getAllocator(), textureSlot.image, textureSlot.allocation);

            VLX_ERROR("Failed to create image view {}", vkResultToString(result));

            return {};
        }

        return add(textureSlot);
    }
    
    TextureHandle TexturePool::adopt(VkImage image, const TextureInfo& info)
    {
        TextureSlot slot;
        slot.image = image;
        slot.format = info.format;
        slot.extent = info.extent;

        VkImageViewCreateInfo viewCI{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        viewCI.image = image;
        viewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewCI.format = info.format;
        viewCI.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        if (VkResult result = vkCreateImageView(m_context.getDevice(), &viewCI, nullptr, &slot.view); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create image view {}", vkResultToString(result));
            return {};
        }

        return add(slot);
    }

    void TexturePool::destroy(TextureHandle handle)
    {
        auto resource = get(handle);

        if(!resource)
            return;

        //Ensure the GPU has finished executing all commands that reference the image. TODO make delete queue

        if(resource->view)
            vkDestroyImageView(m_context.getDevice(), resource->view, nullptr);

        if(resource->allocation && resource->image)
            vmaDestroyImage(m_context.getAllocator(), resource->image, resource->allocation);

        remove(handle); 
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
} //namespace vlx::gpu::vk