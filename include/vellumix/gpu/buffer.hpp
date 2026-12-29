#ifndef VLX_GPU_BUFFER_HPP
#define VLX_GPU_BUFFER_HPP

#include <cstdint>
#include <memory>

#include "vellumix/core/handle.hpp"

#include "device.hpp"

namespace vlx::gpu
{
    enum class BufferUsage { Vertex, Index, Readback, Storage };

    enum class BufferUpdates
    {
        Rarely,
        EveryFrame
    };

    enum class BufferState
    {
        ComputeWrite,
        Read
    };

    using BufferHandle = core::Handle<struct BufferTag>;

    struct BufferDesc
    {
        BufferUsage usage{BufferUsage::Vertex};
        const void* data{nullptr};
        uint64_t size{0};
        BufferUpdates updates{BufferUpdates::Rarely};
    };

    class BufferMemory
    {
    public:
        static std::unique_ptr<BufferMemory> create(Device& device, const BufferDesc& desc);
        ~BufferMemory();
        BufferMemory(const BufferMemory&) = delete;
        BufferMemory& operator=(const BufferMemory&) = delete;

        struct Impl;
        Impl& impl();

    private:
        explicit BufferMemory(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };

    class Buffer
    {
    public:
        static std::unique_ptr<Buffer> create(Device& device, const BufferDesc& desc, std::unique_ptr<BufferMemory> memory = nullptr);
        ~Buffer();
        Buffer(const Buffer&) = delete;
        Buffer& operator=(const Buffer&) = delete;

        bool write(uint64_t offset, const void* data, uint64_t size);
        const void* getMappedData() const;
        uint64_t getDeviceAddress() const;

        struct Impl;
        Impl& impl();
        const Impl& impl() const;

    private:
        explicit Buffer(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };

} //namespace vlx::gpu

#endif //VLX_GPU_BUFFER_HPP