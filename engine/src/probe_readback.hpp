#ifndef VLX_ENGINE_PROBE_READBACK_HPP
#define VLX_ENGINE_PROBE_READBACK_HPP

#include "probe_cache.hpp"

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace vlx::engine
{
    class ProbeReadback
    {
    public:
        static constexpr uint32_t k_surfaceCount = 4;
        static constexpr std::array<uint32_t, k_surfaceCount> k_texelBytes{4, 2, 2, 4};

        struct Look
        {
            ProbeCell cell;
            math::Vec3 position{0.0f};
            double time{0.0};
            uint32_t moves{0};
            bool fillsScene{false};
            bool isIncomplete{false};
        };

        struct Layout
        {
            gpu::Extent2D extent;
            gpu::Extent2D tile;
            uint32_t columns{1};
        };

        using Receiver = std::function<void(const Look& look, std::span<const uint32_t> pictures)>;

        explicit ProbeReadback(gpu::Device& device);

        void clear();
        bool isEmpty() const;
        void collect(const Receiver& receiver);
        bool save(gpu::CommandList& commands, std::span<const gpu::TextureHandle, k_surfaceCount> surfaces, const Layout& layout, std::span<const Look> looks);
        void forget(const math::AABB& area);

    private:
        struct SavedLook
        {
            Look look;
            bool isOutdated{false};
        };

        struct Frame
        {
            std::array<std::unique_ptr<gpu::Buffer>, k_surfaceCount> buffers;
            uint64_t texelCapacity{0};
            Layout layout;
            std::vector<SavedLook> looks;
        };

        bool reserve(Frame& frame, uint64_t texels);
        std::span<const uint32_t> readTile(const Frame& frame, uint32_t tile);

        gpu::Device& m_device;
        std::array<Frame, gpu::CommandQueue::k_framesInFlight> m_frames;
        uint32_t m_current{0};
        std::vector<uint32_t> m_words;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_READBACK_HPP
