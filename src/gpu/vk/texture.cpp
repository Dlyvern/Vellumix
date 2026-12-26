#include "vellumix/gpu/texture.hpp"

#include "vellumix/core/log.hpp"

#include "texture_pool.hpp"
#include "device_impl.hpp"
#include "vk_format.hpp"
#include <vulkan/vulkan_core.h>

namespace vlx::gpu
{
    struct Texture::Impl
    {
        vk::TexturePool* pool{nullptr};
        TextureHandle handle;
    };

    Texture::Impl& Texture::impl()
    {
        return *m_impl;
    }

    Texture::Texture(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    std::unique_ptr<Texture> Texture::create(Device& device, const TextureDesc& desc)
    {
        const bool isSrgb = desc.format == Format::BGRA8Srgb || desc.format == Format::RGBA8Srgb;

        if(desc.usage == TextureUsage::StorageColorTarget && (isSrgb || desc.mipLevels > 1))
        {
            VLX_ERROR("A texture that compute shaders write can not have an sRGB format or mip levels");
            return nullptr;
        }

        auto impl = std::make_unique<Impl>();
        impl->pool = device.impl().texturePool.get();

        vk::TextureInfo textureInfo{};
        textureInfo.extent = {.width = desc.extent.width, .height = desc.extent.height};
        textureInfo.format = vk::toVkFormat(desc.format);
        textureInfo.mipLevels = desc.mipLevels;
        textureInfo.data = desc.data;

        if(desc.data)
            textureInfo.dataSize = vk::getTextureSize(textureInfo.format, textureInfo.extent, desc.mipLevels);

        if(desc.usage == TextureUsage::ColorTarget)
            textureInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        else if(desc.usage == TextureUsage::StorageColorTarget)
            textureInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        else if(desc.usage == TextureUsage::DepthTarget)
            textureInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        else if(desc.usage == TextureUsage::SampledDepthTarget)
            textureInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        else if(desc.usage == TextureUsage::Sampled)
            textureInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        else
        {
            VLX_ERROR("Invalid texture usage");
            return nullptr;
        }

        impl->handle = impl->pool->create(textureInfo);

        if(!impl->handle.valid())
            return nullptr;

        return std::unique_ptr<Texture>(new Texture(std::move(impl)));
    }

    Texture::~Texture()
    {
        m_impl->pool->destroy(m_impl->handle);
    }

    TextureHandle Texture::getHandle() const
    {
        return m_impl->handle;
    }

    uint32_t Texture::getIndex() const
    {
        return m_impl->handle.index;
    }

    bool Texture::update(const void* data)
    {
        if(!data)
        {
            VLX_ERROR("Texture update without data");
            return false;
        }

        const auto* slot = m_impl->pool->get(m_impl->handle);

        if(!slot)
            return false;

        const uint64_t dataSize = vk::getTextureSize(slot->format, slot->extent, slot->mipLevels);

        return m_impl->pool->update(m_impl->handle, data, dataSize);
    }

} //namespace vlx::gpu
