#include "vellumix/gpu/range_allocator.hpp"

#include "device_impl.hpp"
#include "vk_errors.hpp"

#include "vellumix/core/log.hpp"

#include <utility>

namespace vlx::gpu
{
    struct VirtualBlock
    {
        VmaVirtualBlock handle{VK_NULL_HANDLE};

        VirtualBlock() = default;
        VirtualBlock(const VirtualBlock&) = delete;
        VirtualBlock& operator=(const VirtualBlock&) = delete;

        ~VirtualBlock()
        {
            if(handle)
                vmaDestroyVirtualBlock(handle);
        }
    };

    struct Range::Impl
    {
        std::shared_ptr<VirtualBlock> block;
        vk::DeletionQueue* deletions{nullptr};
        VmaVirtualAllocation allocation{VK_NULL_HANDLE};
        uint64_t offset{0};

        ~Impl()
        {
            if(allocation)
                deletions->add([block = block, allocation = allocation] { vmaVirtualFree(block->handle, allocation); });
        }
    };

    struct RangeAllocator::Impl
    {
        std::shared_ptr<VirtualBlock> block;
        vk::DeletionQueue* deletions{nullptr};
    };

    Range::Range() = default;
    Range::~Range() = default;
    Range::Range(Range&& other) noexcept = default;
    Range& Range::operator=(Range&& other) noexcept = default;

    Range::Range(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    uint64_t Range::getOffset() const
    {
        return m_impl ? m_impl->offset : 0;
    }

    std::unique_ptr<RangeAllocator> RangeAllocator::create(Device& device, uint64_t size)
    {
        auto impl = std::make_unique<Impl>();
        impl->block = std::make_shared<VirtualBlock>();
        impl->deletions = device.impl().deletions.get();

        VmaVirtualBlockCreateInfo blockCI{};
        blockCI.size = size;

        if(VkResult result = vmaCreateVirtualBlock(&blockCI, &impl->block->handle); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create a range allocator: {}", vk::vkResultToString(result));
            return nullptr;
        }

        return std::unique_ptr<RangeAllocator>(new RangeAllocator(std::move(impl)));
    }

    RangeAllocator::RangeAllocator(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    RangeAllocator::~RangeAllocator() = default;

    std::optional<Range> RangeAllocator::allocate(uint64_t size)
    {
        if(size == 0)
            return std::nullopt;

        auto range = std::make_unique<Range::Impl>();
        range->block = m_impl->block;
        range->deletions = m_impl->deletions;

        VmaVirtualAllocationCreateInfo allocationCI{};
        allocationCI.size = size;

        if(vmaVirtualAllocate(m_impl->block->handle, &allocationCI, &range->allocation, &range->offset) != VK_SUCCESS)
            return std::nullopt;

        return Range(std::move(range));
    }

    uint64_t RangeAllocator::getFreeSize() const
    {
        VmaStatistics statistics{};
        vmaGetVirtualBlockStatistics(m_impl->block->handle, &statistics);

        return statistics.blockBytes - statistics.allocationBytes;
    }
} //namespace vlx::gpu
