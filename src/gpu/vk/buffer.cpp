#include "vellumix/gpu/buffer.hpp"

#include "buffer_impl.hpp"
#include "device_impl.hpp"

#include "vellumix/core/log.hpp"

#include <utility>

namespace vlx::gpu
{
    struct BufferMemory::Impl
    {
        vk::BackgroundMemory* memory{nullptr};
        BufferUsage usage{BufferUsage::Vertex};
        uint64_t size{0};
        vk::AllocatedBuffer buffer;
    };

    BufferMemory::BufferMemory(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    BufferMemory::~BufferMemory()
    {
        if(!m_impl->buffer.buffer)
            return;

        m_impl->memory->announceDestroy(m_impl->buffer.allocation);
        m_impl->memory->destroy(m_impl->buffer);
    }

    std::unique_ptr<BufferMemory> BufferMemory::create(Device& device, const BufferDesc& desc)
    {
        if(desc.size == 0 || desc.usage == BufferUsage::Readback || desc.updates == BufferUpdates::EveryFrame)
        {
            VLX_ERROR("Only buffers that have a size and rarely change can prepare their memory");
            return nullptr;
        }

        auto impl = std::make_unique<Impl>();
        impl->memory = device.impl().backgroundMemory.get();
        impl->usage = desc.usage;
        impl->size = desc.size;
        impl->buffer = impl->memory->createBuffer(vk::BufferPool::makeBufferInfo(desc));

        if(!impl->buffer.buffer)
            return nullptr;

        return std::unique_ptr<BufferMemory>(new BufferMemory(std::move(impl)));
    }

    BufferMemory::Impl& BufferMemory::impl()
    {
        return *m_impl;
    }

    std::unique_ptr<Buffer> Buffer::create(Device& device, const BufferDesc& desc, std::unique_ptr<BufferMemory> memory)
    {
        if(memory && (memory->impl().usage != desc.usage || memory->impl().size != desc.size || desc.updates == BufferUpdates::EveryFrame))
        {
            VLX_ERROR("The prepared memory belongs to another kind of buffer");
            return nullptr;
        }

        auto impl = std::make_unique<Buffer::Impl>();

        impl->pool = device.impl().bufferPool.get();

        impl->handle = impl->pool->create(desc, memory ? std::exchange(memory->impl().buffer, {}) : vk::AllocatedBuffer{});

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
    
    bool Buffer::write(uint64_t offset, const void* data, uint64_t size)
    {
        return m_impl->pool->write(m_impl->handle, offset, data, size);
    }

    const void* Buffer::getMappedData() const
    {
        const vk::BufferSlot* slot = m_impl->pool->get(m_impl->handle);
        return slot ? slot->mapped : nullptr;
    }

    uint64_t Buffer::getDeviceAddress() const
    {
        const vk::BufferSlot* slot = m_impl->pool->get(m_impl->handle);
        return slot ? slot->address : 0;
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