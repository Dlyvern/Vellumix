#ifndef VLX_ENGINE_SCENE_TABLE_HPP
#define VLX_ENGINE_SCENE_TABLE_HPP

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/device.hpp"

#include <array>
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
        explicit SceneTable(gpu::Device& device);

        void markChanges(std::span<const std::byte> previous, std::span<const std::byte> current);
        void markAll();

        uint64_t upload(gpu::CommandList& commands, std::span<const std::byte> data);

    private:
        static constexpr size_t k_blockBytes = 4096;

        struct Copy
        {
            std::unique_ptr<gpu::Buffer> buffer;
            uint64_t size{0};
            std::vector<uint8_t> outdated;
        };

        static size_t getBlockCount(size_t bytes);

        gpu::Device& m_device;
        std::array<Copy, gpu::CommandQueue::k_framesInFlight> m_copies;
        uint64_t m_frame{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_TABLE_HPP
