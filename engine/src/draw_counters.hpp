#ifndef VLX_ENGINE_DRAW_COUNTERS_HPP
#define VLX_ENGINE_DRAW_COUNTERS_HPP

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/device.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace vlx::engine
{
    enum class DrawGroup
    {
        Camera,
        SunShadows,
        WideSunShadows,
        LocalShadows,
        Probes,
        MovedObjects
    };

    class DrawCounters
    {
    public:
        struct Counts
        {
            uint32_t objects{0};
            uint64_t triangles{0};
        };

        static std::unique_ptr<DrawCounters> create(gpu::Device& device);

        DrawCounters(const DrawCounters&) = delete;
        DrawCounters& operator=(const DrawCounters&) = delete;

        bool begin(gpu::CommandList& commands);
        void finish(gpu::CommandList& commands);

        uint64_t getAddress(DrawGroup group) const;
        const Counts& getCounts(DrawGroup group) const;

    private:
        static constexpr size_t k_groupCount = 6;

        struct CounterGpuData
        {
            uint32_t objects{0};
            uint32_t trianglesLow{0};
            uint32_t trianglesHigh{0};
        };

        struct Readback
        {
            std::unique_ptr<gpu::Buffer> buffer;
            bool pending{false};
        };

        DrawCounters() = default;

        std::array<Readback, gpu::CommandQueue::k_framesInFlight> m_readbacks;
        std::array<Counts, k_groupCount> m_counts{};
        gpu::FrameMemory m_memory;
        uint64_t m_frame{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_DRAW_COUNTERS_HPP
