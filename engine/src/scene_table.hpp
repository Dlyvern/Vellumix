#ifndef VLX_ENGINE_SCENE_TABLE_HPP
#define VLX_ENGINE_SCENE_TABLE_HPP

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/device.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace vlx::engine
{
    class SceneTable
    {
    public:
        static constexpr size_t k_copiesWithPrevious = gpu::CommandQueue::k_framesInFlight + 1;

        explicit SceneTable(gpu::Device& device, size_t copyCount = gpu::CommandQueue::k_framesInFlight);

        bool markChanges(std::span<const std::byte> previous, std::span<const std::byte> current);
        void markChanged(size_t firstByte, size_t byteCount);
        void markAll();
        void copyToPrevious(size_t firstByte, size_t byteCount);

        uint64_t upload(gpu::CommandList& commands, std::span<const std::byte> data);
        uint64_t getPreviousAddress() const;

    private:
        static constexpr size_t k_blockBytes = 4096;

        struct Copy
        {
            std::unique_ptr<gpu::Buffer> buffer;
            uint64_t size{0};
            std::vector<uint8_t> outdated;
        };

        static size_t getBlockCount(size_t bytes);
        const Copy* getPreviousCopy() const;
        void fillPreviousCopy(gpu::CommandList& commands, const Copy& current);

        gpu::Device& m_device;
        std::vector<Copy> m_copies;
        std::vector<gpu::BufferRegion> m_newInPrevious;
        uint64_t m_frame{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_TABLE_HPP
