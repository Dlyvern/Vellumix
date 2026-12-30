#include "bindless_set.hpp"
#include "vk_errors.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/gpu/texture_tiling.hpp"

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
        imageInfo.imageView = view;
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = m_set;
        write.dstBinding = 0;
        write.dstArrayElement = index;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        write.pImageInfo = &imageInfo;

        vkUpdateDescriptorSets(m_context.getDevice(), 1, &write, 0, nullptr);
    }

    void BindlessSet::setImage(uint32_t index, VkImageView view)
    {
        if(index >= k_maxTextures)
        {
            VLX_ERROR("Bindless index {} out of range (max {})", index, k_maxTextures);
            return;
        }

        VkDescriptorImageInfo imageInfo{};
        imageInfo.imageView = view;
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = m_set;
        write.dstBinding = 2;
        write.dstArrayElement = index;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        write.pImageInfo = &imageInfo;

        vkUpdateDescriptorSets(m_context.getDevice(), 1, &write, 0, nullptr);
    }

    void BindlessSet::fill(VkImageView view)
    {
        VkDescriptorImageInfo imageInfo{};
        imageInfo.imageView = view;
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        std::vector<VkDescriptorImageInfo> infos(k_maxTextures, imageInfo);

        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = m_set;
        write.dstBinding = 0;
        write.dstArrayElement = 0;
        write.descriptorCount = k_maxTextures;  // and write all of them
        write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        write.pImageInfo = infos.data();

        vkUpdateDescriptorSets(m_context.getDevice(), 1, &write, 0, nullptr);
    }

    void BindlessSet::destroy()
    {
        VkDevice device = m_context.getDevice();

        for(VkSampler& sampler : m_samplers)
        {
            if(sampler)
                vkDestroySampler(device, sampler, nullptr);

            sampler = VK_NULL_HANDLE;
        }

        if(m_pool)
            vkDestroyDescriptorPool(device, m_pool, nullptr); // also frees m_set

        if(m_layout)
            vkDestroyDescriptorSetLayout(device, m_layout, nullptr);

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

        createSamplers();

        constexpr uint32_t k_samplerCount = static_cast<uint32_t>(SamplerSlot::Count);

        constexpr uint32_t k_bindingCount = 3;
        constexpr VkShaderStageFlags k_stages = VK_SHADER_STAGE_ALL_GRAPHICS | VK_SHADER_STAGE_COMPUTE_BIT;
        constexpr VkDescriptorBindingFlags k_changingArray = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;

        VkDescriptorSetLayoutBinding bindings[k_bindingCount]{};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        bindings[0].descriptorCount = k_maxTextures;
        bindings[0].stageFlags = k_stages;

        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        bindings[1].descriptorCount = k_samplerCount;
        bindings[1].stageFlags = k_stages;
        bindings[1].pImmutableSamplers = m_samplers.data();

        bindings[2].binding = 2;
        bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[2].descriptorCount = k_maxTextures;
        bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

        const VkDescriptorBindingFlags bindingFlags[k_bindingCount]{k_changingArray, 0, k_changingArray};

        VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
        flagsInfo.bindingCount = k_bindingCount;
        flagsInfo.pBindingFlags = bindingFlags;

        VkDescriptorSetLayoutCreateInfo layoutCI{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        layoutCI.pNext = &flagsInfo;
        layoutCI.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
        layoutCI.bindingCount = k_bindingCount;
        layoutCI.pBindings = bindings;

        if(VkResult result = vkCreateDescriptorSetLayout(device, &layoutCI, nullptr, &m_layout);
            result != VK_SUCCESS)
            throw std::runtime_error("Failed to create descriptor set layout: " + vkResultToString(result));

        const VkDescriptorPoolSize poolSizes[k_bindingCount]
        {
            {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, k_maxTextures},
            {VK_DESCRIPTOR_TYPE_SAMPLER, k_samplerCount},
            {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, k_maxTextures}
        };

        VkDescriptorPoolCreateInfo poolCI{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        poolCI.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
        poolCI.maxSets = 1;
        poolCI.poolSizeCount = k_bindingCount;
        poolCI.pPoolSizes = poolSizes;

        if(VkResult result = vkCreateDescriptorPool(device, &poolCI, nullptr, &m_pool); result != VK_SUCCESS)
            throw std::runtime_error("Failed to create descriptor pool: " + vkResultToString(result));


        VkDescriptorSetAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocateInfo.descriptorPool = m_pool;
        allocateInfo.descriptorSetCount = 1;
        allocateInfo.pSetLayouts = &m_layout;

        if(VkResult result = vkAllocateDescriptorSets(device, &allocateInfo, &m_set); result != VK_SUCCESS)
            throw std::runtime_error("Failed to allocate descriptor sets: " + vkResultToString(result));
    }

    void BindlessSet::createSamplers()
    {
        VkDevice device = m_context.getDevice();

        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(m_context.getPhysicalDevice(), &properties);

        auto makeSampler = [&](SamplerSlot slot, const VkSamplerCreateInfo& samplerCI)
        {
            VkSampler& sampler = m_samplers[static_cast<size_t>(slot)];

            if(VkResult result = vkCreateSampler(device, &samplerCI, nullptr, &sampler); result != VK_SUCCESS)
                throw std::runtime_error("Failed to create sampler: " + vkResultToString(result));
        };

        VkSamplerCreateInfo linearRepeat{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        linearRepeat.magFilter = VK_FILTER_LINEAR;
        linearRepeat.minFilter = VK_FILTER_LINEAR;
        linearRepeat.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        linearRepeat.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        linearRepeat.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        linearRepeat.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        linearRepeat.anisotropyEnable = VK_TRUE;
        linearRepeat.maxAnisotropy = std::min(16.0f, properties.limits.maxSamplerAnisotropy);
        linearRepeat.maxLod = VK_LOD_CLAMP_NONE;
        makeSampler(SamplerSlot::LinearRepeat, linearRepeat);

        VkSamplerCreateInfo linearClamp = linearRepeat;
        linearClamp.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        linearClamp.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        linearClamp.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        makeSampler(SamplerSlot::LinearClamp, linearClamp);

        VkSamplerCreateInfo repeatSideways = linearRepeat;
        repeatSideways.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        makeSampler(SamplerSlot::LinearRepeatSideways, repeatSideways);

        VkSamplerCreateInfo repeatUpDown = linearRepeat;
        repeatUpDown.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        makeSampler(SamplerSlot::LinearRepeatUpDown, repeatUpDown);

        static_assert(getSamplerIndex(TextureTiling::Repeat) == static_cast<uint32_t>(SamplerSlot::LinearRepeat));
        static_assert(getSamplerIndex(TextureTiling::OnlySideways) == static_cast<uint32_t>(SamplerSlot::LinearRepeatSideways));
        static_assert(getSamplerIndex(TextureTiling::OnlyUpDown) == static_cast<uint32_t>(SamplerSlot::LinearRepeatUpDown));
        static_assert(getSamplerIndex(TextureTiling::Off) == static_cast<uint32_t>(SamplerSlot::LinearClamp));

        VkSamplerCreateInfo nearestClamp{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        nearestClamp.magFilter = VK_FILTER_NEAREST;
        nearestClamp.minFilter = VK_FILTER_NEAREST;
        nearestClamp.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        nearestClamp.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        nearestClamp.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        nearestClamp.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        nearestClamp.maxLod = VK_LOD_CLAMP_NONE;
        makeSampler(SamplerSlot::NearestClamp, nearestClamp);

        VkSamplerCreateInfo depthCompare{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        depthCompare.magFilter = VK_FILTER_LINEAR;
        depthCompare.minFilter = VK_FILTER_LINEAR;
        depthCompare.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        depthCompare.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        depthCompare.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        depthCompare.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        depthCompare.compareEnable = VK_TRUE;
        depthCompare.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        depthCompare.maxLod = 0.0f;
        makeSampler(SamplerSlot::DepthCompare, depthCompare);
    }
} //namespace vlx::gpu::vk
