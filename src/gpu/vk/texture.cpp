#include "vellumix/gpu/texture.hpp"

#include "vellumix/core/log.hpp"

#include "texture_pool.hpp"
#include "device_impl.hpp"
#include "vk_format.hpp"
#include <vulkan/vulkan_core.h>

#include <optional>
#include <utility>

namespace vlx::gpu
{
    struct Texture::Impl
    {
        static std::optional<vk::TextureInfo> describe(const TextureDesc& desc);

        vk::TexturePool* pool{nullptr};
        TextureHandle handle;
    };

    struct TextureMemory::Impl
    {
        bool fits(const vk::TextureInfo& info) const;

        vk::BackgroundMemory* memory{nullptr};
        vk::TextureInfo info;
        vk::AllocatedImage image;
    };

    bool TextureMemory::Impl::fits(const vk::TextureInfo& other) const
    {
        return info.format == other.format && info.extent.width == other.extent.width && info.extent.height == other.extent.height && info.usage == other.usage && info.mipLevels == other.mipLevels;
    }

    TextureMemory::TextureMemory(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    TextureMemory::~TextureMemory()
    {
        if(!m_impl->image.image)
            return;

        m_impl->memory->announceDestroy(m_impl->image.allocation);
        m_impl->memory->destroy(m_impl->image, VK_NULL_HANDLE);
    }

    std::unique_ptr<TextureMemory> TextureMemory::create(Device& device, const TextureDesc& desc)
    {
        const std::optional<vk::TextureInfo> info = Texture::Impl::describe(desc);

        if(!info || !device.impl().texturePool->isValid(*info))
            return nullptr;

        auto impl = std::make_unique<Impl>();
        impl->memory = device.impl().backgroundMemory.get();
        impl->info = *info;
        impl->image = impl->memory->createImage(vk::TexturePool::makeImageInfo(*info));

        if(!impl->image.image)
            return nullptr;

        return std::unique_ptr<TextureMemory>(new TextureMemory(std::move(impl)));
    }

    TextureMemory::Impl& TextureMemory::impl()
    {
        return *m_impl;
    }

    Texture::Impl& Texture::impl()
    {
        return *m_impl;
    }

    Texture::Texture(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    std::optional<vk::TextureInfo> Texture::Impl::describe(const TextureDesc& desc)
    {
        const bool isSrgb = desc.format == Format::BGRA8Srgb || desc.format == Format::RGBA8Srgb;

        if(desc.usage == TextureUsage::StorageColorTarget && (isSrgb || desc.mipLevels > 1))
        {
            VLX_ERROR("A texture that compute shaders write can not have an sRGB format or mip levels");
            return std::nullopt;
        }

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
            return std::nullopt;
        }

        return textureInfo;
    }

    std::unique_ptr<Texture> Texture::create(Device& device, const TextureDesc& desc, std::unique_ptr<TextureMemory> memory)
    {
        const std::optional<vk::TextureInfo> textureInfo = Impl::describe(desc);

        if(!textureInfo)
            return nullptr;

        if(memory && !memory->impl().fits(*textureInfo))
        {
            VLX_ERROR("The prepared memory belongs to another kind of texture");
            return nullptr;
        }

        auto impl = std::make_unique<Impl>();
        impl->pool = device.impl().texturePool.get();
        impl->handle = impl->pool->create(*textureInfo, memory ? std::exchange(memory->impl().image, {}) : vk::AllocatedImage{});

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

    bool Texture::uploadNextPart(const void* data, uint64_t maxBytes)
    {
        if(!data)
        {
            VLX_ERROR("Texture upload without data");
            return false;
        }

        return m_impl->pool->uploadNextPart(m_impl->handle, data, maxBytes);
    }

    uint64_t Texture::getMissingBytes() const
    {
        return m_impl->pool->getMissingBytes(m_impl->handle);
    }
} //namespace vlx::gpu
