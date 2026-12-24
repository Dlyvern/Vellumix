#include "vellumix/gpu/buffer.hpp"

#include "buffer_impl.hpp"
#include "device_impl.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::gpu
{
    std::unique_ptr<Buffer> Buffer::create(Device& device, const BufferDesc& desc)
    {
        auto impl = std::make_unique<Buffer::Impl>();

        impl->pool = device.impl().bufferPool.get();

        impl->handle = impl->pool->create(desc);

        if(!impl->handle.valid())
        {
            VLX_ERROR("Failed to create buffer");
            return nullptr;
        }

        return std::unique_ptr<Buffer>(new Buffer(std::move(impl)));
    }
    
    Buffer::~Buffer()
    {
        m_impl->pool->destroy(m_impl->handle);
    }
    
    const void* Buffer::getMappedData() const
    {
        const vk::BufferSlot* slot = m_impl->pool->get(m_impl->handle);
        return slot ? slot->mapped : nullptr;
    }

    Buffer::Impl& Buffer::impl()
    {
        return *m_impl;
    }

    const Buffer::Impl& Buffer::impl() const
    {
        return *m_impl;
    }

    Buffer::Buffer(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }
} //namespace vlx::gpu