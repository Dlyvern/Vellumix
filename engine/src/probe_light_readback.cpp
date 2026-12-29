#include "probe_light_readback.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace vlx::engine
{
    ProbeLightReadback::ProbeLightReadback(gpu::Device& device) : m_device(device)
    {

    }

    void ProbeLightReadback::clear()
    {
        for(Frame& frame : m_frames)
            frame.places.clear();
    }

    bool ProbeLightReadback::isEmpty() const
    {
        return std::ranges::all_of(m_frames, [](const Frame& frame) { return frame.places.empty(); });
    }

    void ProbeLightReadback::collect(const Receiver& receiver)
    {
        m_current = (m_current + 1) % static_cast<uint32_t>(m_frames.size());

        Frame& frame = m_frames[m_current];
        m_light.lighting = frame.lighting;

        for(uint32_t tile = 0; tile < frame.places.size(); ++tile)
        {
            readTile(frame, tile);
            receiver(frame.places[tile], m_light);
        }

        frame.places.clear();
    }

    void ProbeLightReadback::save(gpu::CommandList& commands, gpu::TextureHandle lights, gpu::Extent2D extent, const ProbeLighting& lighting, std::span<const Place> places)
    {
        Frame& frame = m_frames[m_current];
        const uint64_t texels = uint64_t(extent.width) * extent.height;

        if(texels > frame.texelCapacity)
        {
            frame.buffer = gpu::Buffer::create(m_device, {gpu::BufferUsage::Readback, nullptr, texels * sizeof(uint32_t)});
            frame.texelCapacity = frame.buffer ? texels : 0;
        }

        if(!frame.buffer)
            return;

        commands.copyToBuffer(lights, *frame.buffer);

        frame.width = extent.width;
        frame.lighting = lighting;
        frame.places.assign(places.begin(), places.end());
    }

    void ProbeLightReadback::readTile(const Frame& frame, uint32_t tile)
    {
        const uint32_t columns = frame.width / ProbeLight::k_side;
        const size_t left = static_cast<size_t>(tile % columns) * ProbeLight::k_side;
        const size_t top = static_cast<size_t>(tile / columns) * ProbeLight::k_side;
        const auto* texels = static_cast<const uint32_t*>(frame.buffer->getMappedData());

        for(size_t row = 0; row < ProbeLight::k_side; ++row)
            std::memcpy(m_light.words.data() + row * ProbeLight::k_side, texels + (top + row) * frame.width + left, ProbeLight::k_side * sizeof(uint32_t));
    }
} //namespace vlx::engine
