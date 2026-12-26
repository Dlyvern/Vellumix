#ifndef VLX_GPU_RANGE_ALLOCATOR_HPP
#define VLX_GPU_RANGE_ALLOCATOR_HPP

#include <cstdint>
#include <memory>
#include <optional>

#include "device.hpp"

namespace vlx::gpu
{
    class Range
    {
    public:
        Range();
        ~Range();
        Range(Range&& other) noexcept;
        Range& operator=(Range&& other) noexcept;

        uint64_t getOffset() const;

    private:
        friend class RangeAllocator;
        struct Impl;

        explicit Range(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };

    class RangeAllocator
    {
    public:
        static std::unique_ptr<RangeAllocator> create(Device& device, uint64_t size);
        ~RangeAllocator();
        RangeAllocator(const RangeAllocator&) = delete;
        RangeAllocator& operator=(const RangeAllocator&) = delete;

        std::optional<Range> allocate(uint64_t size);
        uint64_t getFreeSize() const;

    private:
        struct Impl;

        explicit RangeAllocator(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::gpu

#endif //VLX_GPU_RANGE_ALLOCATOR_HPP
