#include "probe_readback.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace vlx::engine
{
    ProbeReadback::ProbeReadback(gpu::Device& device) : m_device(device)
    {

    }

    void ProbeReadback::clear()
    {
        for(Frame& frame : m_frames)
            frame.looks.clear();
    }

    bool ProbeReadback::isEmpty() const
    {
        return std::ranges::all_of(m_frames, [](const Frame& frame) { return frame.looks.empty(); });
    }

    void ProbeReadback::collect(const Receiver& receiver)
    {
        m_current = (m_current + 1) % static_cast<uint32_t>(m_frames.size());

        Frame& frame = m_frames[m_current];

        for(uint32_t tile = 0; tile < frame.looks.size(); ++tile)
        {
            const SavedLook& saved = frame.looks[tile];

            if(!saved.isOutdated)
                receiver(saved.look, readTile(frame, tile));
        }

        frame.looks.clear();
    }

    bool ProbeReadback::save(gpu::CommandList& commands, std::span<const gpu::TextureHandle, k_surfaceCount> surfaces, const Layout& layout, std::span<const Look> looks)
    {
        Frame& frame = m_frames[m_current];

        if(!reserve(frame, static_cast<uint64_t>(layout.extent.width) * layout.extent.height))
            return false;

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
            commands.copyToBuffer(surfaces[i], *frame.buffers[i]);

        frame.layout = layout;

        for(const Look& look : looks)
            frame.looks.push_back({look});

        return true;
    }

    void ProbeReadback::forget(const math::AABB& area)
    {
        for(Frame& frame : m_frames)
        {
            for(SavedLook& saved : frame.looks)
                saved.isOutdated = saved.isOutdated || math::contains(area, saved.look.position);
        }
    }

    bool ProbeReadback::reserve(Frame& frame, uint64_t texels)
    {
        if(texels <= frame.texelCapacity)
            return true;

        frame.texelCapacity = 0;

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
        {
            frame.buffers[i] = gpu::Buffer::create(m_device, {gpu::BufferUsage::Readback, nullptr, texels * k_texelBytes[i]});

            if(!frame.buffers[i])
                return false;
        }

        frame.texelCapacity = texels;
        return true;
    }

    std::span<const uint32_t> ProbeReadback::readTile(const Frame& frame, uint32_t tile)
    {
        const Layout& layout = frame.layout;
        const size_t left = static_cast<size_t>(tile % layout.columns) * layout.tile.width;
        const size_t top = static_cast<size_t>(tile / layout.columns) * layout.tile.height;
        const size_t texels = static_cast<size_t>(layout.tile.width) * layout.tile.height;

        m_words.resize(texels * 3);

        std::byte* target = reinterpret_cast<std::byte*>(m_words.data());

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
        {
            const std::byte* source = static_cast<const std::byte*>(frame.buffers[i]->getMappedData());
            const size_t rowBytes = static_cast<size_t>(layout.tile.width) * k_texelBytes[i];

            for(size_t row = 0; row < layout.tile.height; ++row, target += rowBytes)
                std::memcpy(target, source + ((top + row) * layout.extent.width + left) * k_texelBytes[i], rowBytes);
        }

        const std::span<const uint32_t> words(m_words);
        const std::span<const uint32_t> glow = words.last(texels);
        const bool glows = std::any_of(glow.begin(), glow.end(), [](uint32_t texel) { return texel != 0; });

        return glows ? words : words.first(words.size() - texels);
    }
} //namespace vlx::engine
