#include "bindless_set.hpp"
#include "vk_errors.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace vlx::gpu::vk
{
    std::unique_ptr<BindlessSet> BindlessSet::create(Context& context)
    {
        try
        {
            return std::unique_ptr<BindlessSet>(new BindlessSet(context));
        } 
        catch (const std::exception& ex)
        {
            VLX_ERROR("Failed to create bindless set: {}", ex.what());
            return nullptr;
        }
    }

    BindlessSet::~BindlessSet()
    {
        destroy();
    }

    void BindlessSet::setTexture(uint32_t index, VkImageView view)
    {
        if(index >= k_maxTextures)
        {
            VLX_ERROR("Bindless index {} out of range (max {})", index, k_maxTextures);
            return;
        }

        VkDescriptorImageInfo imageInfo{};
        imageInfo.sampler = m_sampler;
        imageInfo.imageView = view;
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = m_set;
        write.dstBinding = 0;
        write.dstArrayElement = index;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &imageInfo;

        vkUpdateDescriptorSets(m_context.getDevice(), 1, &write, 0, nullptr);
    }

    void BindlessSet::fill(VkImageView view)
    {
        VkDescriptorImageInfo imageInfo{};
        imageInfo.sampler = m_sampler;
        imageInfo.imageView = view;
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        std::vector<VkDescriptorImageInfo> infos(k_maxTextures, imageInfo);

        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = m_set;
        write.dstBinding = 0;
        write.dstArrayElement = 0;
        write.descriptorCount = k_maxTextures;  // and write all of them
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = infos.data();

        vkUpdateDescriptorSets(m_context.getDevice(), 1, &write, 0, nullptr);
    }
    
    void BindlessSet::destroy()
    {
        VkDevice device = m_context.getDevice();

        if(m_sampler)
            vkDestroySampler(device, m_sampler, nullptr);

        if(m_pool)
            vkDestroyDescriptorPool(device, m_pool, nullptr); // also frees m_set

        if(m_layout)
            vkDestroyDescriptorSetLayout(device, m_layout, nullptr);

        m_sampler = VK_NULL_HANDLE;
        m_pool = VK_NULL_HANDLE;
        m_set = VK_NULL_HANDLE;
        m_layout = VK_NULL_HANDLE;
    }

    VkDescriptorSetLayout BindlessSet::getLayout() const
    {
        return m_layout;
    }

    VkDescriptorSet BindlessSet::getSet() const
    {
        return m_set;
    }


    BindlessSet::BindlessSet(Context& context) : m_context(context)
    {
        try
        {
            init();
        }
        catch(...)
        {
            destroy();
            throw;
        }
    }

    void BindlessSet::init()
    {
        VkDevice device = m_context.getDevice();

        VkDescriptorSetLayoutBinding binding{};
        binding.binding = 0;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        binding.descriptorCount = k_maxTextures;
        binding.stageFlags = VK_SHADER_STAGE_ALL_GRAPHICS;

        VkDescriptorBindingFlags bindingFlags = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT |
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT |
        VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;

        VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
        flagsInfo.bindingCount = 1;
        flagsInfo.pBindingFlags = &bindingFlags;

        VkDescriptorSetLayoutCreateInfo layoutCI{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        layoutCI.pNext = &flagsInfo;
        layoutCI.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
        layoutCI.bindingCount = 1;
        layoutCI.pBindings = &binding;

        if(VkResult result = vkCreateDescriptorSetLayout(device, &layoutCI, nullptr, &m_layout);
            result != VK_SUCCESS)
            throw std::runtime_error("Failed to create descriptor set layout: " + vkResultToString(result));

        VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, k_maxTextures};

        VkDescriptorPoolCreateInfo poolCI{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        poolCI.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
        poolCI.maxSets = 1;
        poolCI.poolSizeCount = 1;
        poolCI.pPoolSizes = &poolSize;

        if(VkResult result = vkCreateDescriptorPool(device, &poolCI, nullptr, &m_pool); result != VK_SUCCESS)
            throw std::runtime_error("Failed to create descriptor pool: " + vkResultToString(result));


        VkDescriptorSetAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocateInfo.descriptorPool = m_pool;
        allocateInfo.descriptorSetCount = 1;
        allocateInfo.pSetLayouts = &m_layout;

        if(VkResult result = vkAllocateDescriptorSets(device, &allocateInfo, &m_set); result != VK_SUCCESS)
            throw std::runtime_error("Failed to allocate descriptor sets: " + vkResultToString(result));

        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(m_context.getPhysicalDevice(), &properties);

        VkSamplerCreateInfo samplerCI{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        samplerCI.magFilter = VK_FILTER_LINEAR;
        samplerCI.minFilter = VK_FILTER_LINEAR;
        samplerCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        samplerCI.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerCI.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerCI.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerCI.anisotropyEnable = VK_TRUE;
        samplerCI.maxAnisotropy = std::min(16.0f, properties.limits.maxSamplerAnisotropy);
        samplerCI.maxLod = VK_LOD_CLAMP_NONE;

        if(VkResult result = vkCreateSampler(device, &samplerCI, nullptr, &m_sampler); result != VK_SUCCESS)
            throw std::runtime_error("Failed to create sampler: " + vkResultToString(result));
    }
} //namespace vlx::gpu::vk

