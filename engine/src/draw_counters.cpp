#include "draw_counters.hpp"

#include <cstring>

namespace vlx::engine
{
    std::unique_ptr<DrawCounters> DrawCounters::create(gpu::Device& device)
    {
        auto counters = std::unique_ptr<DrawCounters>(new DrawCounters());

        for(Readback& readback : counters->m_readbacks)
        {
            readback.buffer = gpu::Buffer::create(device, {gpu::BufferUsage::Readback, nullptr, k_groupCount * sizeof(CounterGpuData)});

            if(!readback.buffer)
                return nullptr;
        }

        return counters;
    }

    bool DrawCounters::begin(gpu::CommandList& commands)
    {
        Readback& readback = m_readbacks[m_frame % m_readbacks.size()];

        if(readback.pending)
        {
            const auto* finished = static_cast<const CounterGpuData*>(readback.buffer->getMappedData());

            for(size_t i = 0; i < k_groupCount; ++i)
                m_counts[i] = {finished[i].objects, (uint64_t(finished[i].trianglesHigh) << 32) | finished[i].trianglesLow};
        }

        readback.pending = false;
        m_memory = commands.allocateFrameMemory(k_groupCount * sizeof(CounterGpuData), 16);

        if(!m_memory.valid())
            return false;

        std::memset(m_memory.data, 0, m_memory.size);
        return true;
    }

    void DrawCounters::finish(gpu::CommandList& commands)
    {
        Readback& readback = m_readbacks[m_frame++ % m_readbacks.size()];

        commands.copyToBuffer(m_memory, *readback.buffer);
        readback.pending = true;
    }

    uint64_t DrawCounters::getAddress(DrawGroup group) const
    {
        return m_memory.deviceAddress + static_cast<size_t>(group) * sizeof(CounterGpuData);
    }

    const DrawCounters::Counts& DrawCounters::getCounts(DrawGroup group) const
    {
        return m_counts[static_cast<size_t>(group)];
    }
} //namespace vlx::engine
