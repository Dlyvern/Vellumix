#ifndef VLX_ENGINE_PROBE_LIGHT_READBACK_HPP
#define VLX_ENGINE_PROBE_LIGHT_READBACK_HPP

#include "probe_cache.hpp"
#include "probe_light.hpp"

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace vlx::engine
{
    class ProbeLightReadback
    {
    public:
        struct Place
        {
            ProbeCell cell;
            math::Vec3 position{0.0f};
        };

        using Receiver = std::function<void(const Place& place, const ProbeLight& light)>;

        explicit ProbeLightReadback(gpu::Device& device);

        void clear();
        bool isEmpty() const;
        void collect(const Receiver& receiver);
        void save(gpu::CommandList& commands, gpu::TextureHandle lights, gpu::Extent2D extent, const ProbeLighting& lighting, std::span<const Place> places);

    private:
        struct Frame
        {
            std::unique_ptr<gpu::Buffer> buffer;
            uint64_t texelCapacity{0};
            uint32_t width{0};
            ProbeLighting lighting;
            std::vector<Place> places;
        };

        void readTile(const Frame& frame, uint32_t tile);

        gpu::Device& m_device;
        std::array<Frame, gpu::CommandQueue::k_framesInFlight> m_frames;
        uint32_t m_current{0};
        ProbeLight m_light;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_LIGHT_READBACK_HPP
