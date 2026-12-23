#include "texture_pool.hpp"

#include "vellumix/core/log.hpp"
#include "vk/context.hpp"
#include "vk_errors.hpp"
#include "vk_format.hpp"
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <bit>
#include <vector>

namespace vlx::gpu::vk
{
    TexturePool::TexturePool(Context& context, BindlessSet& bindless) : m_context(context), m_bindless(bindless)
    {
        VkCommandPoolCreateInfo poolCI{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolCI.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; // short-lived command buffers
        poolCI.queueFamilyIndex = m_context.getQueueFamily();

        if(VkResult result = vkCreateCommandPool(m_context.getDevice(), &poolCI, nullptr, &m_uploadPool); result != VK_SUCCESS)
            VLX_ERROR("Failed to create texture upload command pool: {}", vkResultToString(result));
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

        if(info.data && !m_uploadPool)
        {
            VLX_ERROR("Cannot upload texture data, upload command pool is missing");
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
        auto resource = get(handle);

        if(!resource)
            return;

        if(resource->sampled && handle.index != m_defaultTexture.index)
        {
            if(auto defaultTexture = get(m_defaultTexture))
                m_bindless.setTexture(handle.index, defaultTexture->view);
        }

        // TODO Ensure the GPU has finished executing all commands that
        // reference the image. make delete queue
        if(resource->view)
            vkDestroyImageView(m_context.getDevice(), resource->view, nullptr);

        if(resource->allocation && resource->image)
            vmaDestroyImage(m_context.getAllocator(), resource->image, resource->allocation);

        remove(handle);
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

        if(!m_uploadPool)
        {
            VLX_ERROR("Cannot update texture, upload command pool is missing");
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

        if(m_uploadPool)
            vkDestroyCommandPool(m_context.getDevice(), m_uploadPool, nullptr);
    }

    bool TexturePool::upload(TextureSlot& slot, const TextureInfo& info)
    {
        VkDevice device = m_context.getDevice();
        VmaAllocator allocator = m_context.getAllocator();

        VkBufferCreateInfo bufferCI{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bufferCI.size = info.dataSize;
        bufferCI.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        bufferCI.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo stagingAllocCI{};
        stagingAllocCI.usage = VMA_MEMORY_USAGE_AUTO;
        stagingAllocCI.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;

        VkBuffer staging{VK_NULL_HANDLE};
        VmaAllocation stagingAllocation{VK_NULL_HANDLE};

        if(VkResult result = vmaCreateBuffer(allocator, &bufferCI, &stagingAllocCI, &staging, &stagingAllocation, nullptr); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create staging buffer: {}", vkResultToString(result));
            return false;
        }

        VkCommandBuffer commands{VK_NULL_HANDLE};
        VkFence fence{VK_NULL_HANDLE};

        auto cleanup = [&]()
        {
            if(fence)
                vkDestroyFence(device, fence, nullptr);

            if(commands)
                vkFreeCommandBuffers(device, m_uploadPool, 1, &commands);

            vmaDestroyBuffer(allocator, staging, stagingAllocation);
        };

        if(VkResult result = vmaCopyMemoryToAllocation(allocator, info.data, stagingAllocation, 0, info.dataSize); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to copy pixels to staging buffer: {}", vkResultToString(result));
            cleanup();
            return false;
        }

        VkCommandBufferAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocateInfo.commandPool = m_uploadPool;
        allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocateInfo.commandBufferCount = 1;

        if(VkResult result = vkAllocateCommandBuffers(device, &allocateInfo, &commands); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to allocate upload command buffer: {}", vkResultToString(result));
            commands = VK_NULL_HANDLE;
            cleanup();
            return false;
        }

        VkCommandBufferBeginInfo beginInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

        if(VkResult result = vkBeginCommandBuffer(commands, &beginInfo); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to begin upload command buffer: {}", vkResultToString(result));
            cleanup();
            return false;
        }

        VkImageMemoryBarrier2 toTransfer{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        toTransfer.srcStageMask = slot.layout == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        toTransfer.srcAccessMask = 0;
        toTransfer.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        toTransfer.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        toTransfer.oldLayout = slot.layout;
        toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.image = slot.image;
        toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, info.mipLevels, 0, 1};

        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dependency.imageMemoryBarrierCount = 1;
        dependency.pImageMemoryBarriers = &toTransfer;
        vkCmdPipelineBarrier2(commands, &dependency);

        std::vector<VkBufferImageCopy> regions(info.mipLevels);
        uint64_t offset = 0;

        for(uint32_t level = 0; level < info.mipLevels; ++level)
        {
            const VkExtent2D mip = getMipExtent(info.extent, level);

            VkBufferImageCopy& region = regions[level];
            region.bufferOffset = offset;
            region.bufferRowLength = 0; // 0 = pixels are tightly packed
            region.bufferImageHeight = 0;
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
            region.imageOffset = {0, 0, 0};
            region.imageExtent = {mip.width, mip.height, 1};

            offset += getMipSize(info.format, info.extent, level);
        }

        vkCmdCopyBufferToImage(commands, staging, slot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());

        VkImageMemoryBarrier2 toShader = toTransfer;
        toShader.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        toShader.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        toShader.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        toShader.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        toShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        dependency.pImageMemoryBarriers = &toShader;
        vkCmdPipelineBarrier2(commands, &dependency);

        if(VkResult result = vkEndCommandBuffer(commands); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to end upload command buffer: {}", vkResultToString(result));
            cleanup();
            return false;
        }

        VkFenceCreateInfo fenceCI{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};

        if(VkResult result = vkCreateFence(device, &fenceCI, nullptr, &fence); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create upload fence: {}", vkResultToString(result));
            fence = VK_NULL_HANDLE;
            cleanup();
            return false;
        }

        VkCommandBufferSubmitInfo commandInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        commandInfo.commandBuffer = commands;

        VkSubmitInfo2 submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
        submitInfo.commandBufferInfoCount = 1;
        submitInfo.pCommandBufferInfos = &commandInfo;

        if(VkResult result = vkQueueSubmit2(m_context.getQueue(), 1, &submitInfo, fence); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to submit texture upload: {}", vkResultToString(result));
            cleanup();
            return false;
        }

        if(VkResult result = vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to wait for texture upload: {}", vkResultToString(result));
            vkDeviceWaitIdle(device);
            cleanup();
            return false;
        }

        slot.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        cleanup();
        return true;
    }
} //namespace vlx::gpu::vk
