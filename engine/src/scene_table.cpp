#include "scene_table.hpp"

#include <algorithm>
#include <cstring>

namespace vlx::engine
{
    SceneTable::SceneTable(gpu::Device& device, size_t copyCount) : m_device(device), m_copies(copyCount)
    {

    }

    size_t SceneTable::getBlockCount(size_t bytes)
    {
        return (bytes + k_blockBytes - 1) / k_blockBytes;
    }

    bool SceneTable::markChanges(std::span<const std::byte> previous, std::span<const std::byte> current)
    {
        const size_t blockCount = getBlockCount(current.size());
        bool changed = false;

        for(Copy& copy : m_copies)
            copy.outdated.resize(blockCount, 1);

        for(size_t block = 0; block < blockCount; ++block)
        {
            const size_t first = block * k_blockBytes;
            const size_t size = std::min(k_blockBytes, current.size() - first);

            if(first + size <= previous.size() && std::memcmp(previous.data() + first, current.data() + first, size) == 0)
                continue;

            for(Copy& copy : m_copies)
                copy.outdated[block] = 1;

            changed = true;
        }

        return changed;
    }

    void SceneTable::markChanged(size_t firstByte, size_t byteCount)
    {
        const size_t firstBlock = firstByte / k_blockBytes;
        const size_t blockEnd = getBlockCount(firstByte + byteCount);

        for(Copy& copy : m_copies)
        {
            if(copy.outdated.size() < blockEnd)
                copy.outdated.resize(blockEnd, 1);

            for(size_t block = firstBlock; block < blockEnd; ++block)
                copy.outdated[block] = 1;
        }
    }

    void SceneTable::copyToPrevious(size_t firstByte, size_t byteCount)
    {
        if(!m_newInPrevious.empty() && m_newInPrevious.back().offset + m_newInPrevious.back().size == firstByte)
            m_newInPrevious.back().size += byteCount;
        else
            m_newInPrevious.push_back({firstByte, byteCount});
    }

    void SceneTable::markAll()
    {
        for(Copy& copy : m_copies)
            std::fill(copy.outdated.begin(), copy.outdated.end(), uint8_t(1));
    }

    uint64_t SceneTable::upload(gpu::CommandList& commands, std::span<const std::byte> data)
    {
        if(data.empty())
            return 0;

        Copy& copy = m_copies[m_frame++ % m_copies.size()];
        copy.outdated.resize(getBlockCount(data.size()), 1);

        if(data.size() > copy.size)
        {
            const uint64_t size = data.size() + data.size() / 2;

            copy.buffer = gpu::Buffer::create(m_device, {gpu::BufferUsage::Storage, nullptr, size, gpu::BufferUpdates::EveryFrame});
            copy.size = copy.buffer ? size : 0;
            std::fill(copy.outdated.begin(), copy.outdated.end(), uint8_t(1));

            if(!copy.buffer)
                return 0;
        }

        size_t block = 0;

        while(block < copy.outdated.size())
        {
            if(copy.outdated[block] == 0)
            {
                ++block;
                continue;
            }

            const size_t first = block * k_blockBytes;

            while(block < copy.outdated.size() && copy.outdated[block] != 0)
                copy.outdated[block++] = 0;

            const size_t size = std::min(block * k_blockBytes, data.size()) - first;

            if(!copy.buffer->write(first, data.data() + first, size))
            {
                std::fill(copy.outdated.begin(), copy.outdated.end(), uint8_t(1));
                return 0;
            }
        }

        commands.transition(*copy.buffer, gpu::BufferState::Read);
        fillPreviousCopy(commands, copy);
        return copy.buffer->getDeviceAddress();
    }

    void SceneTable::fillPreviousCopy(gpu::CommandList& commands, const Copy& current)
    {
        const Copy* previous = getPreviousCopy();

        if(previous)
        {
            for(gpu::BufferRegion& region : m_newInPrevious)
                region.size = std::min(region.size, previous->size - std::min(region.offset, previous->size));

            std::erase_if(m_newInPrevious, [](const gpu::BufferRegion& region) { return region.size == 0; });
            commands.copyToBuffer(*current.buffer, *previous->buffer, m_newInPrevious);
        }

        m_newInPrevious.clear();
    }

    const SceneTable::Copy* SceneTable::getPreviousCopy() const
    {
        if(m_frame < 2)
            return nullptr;

        const Copy& copy = m_copies[(m_frame - 2) % m_copies.size()];
        return copy.buffer ? &copy : nullptr;
    }

    uint64_t SceneTable::getPreviousAddress() const
    {
        const Copy* previous = getPreviousCopy();
        return previous ? previous->buffer->getDeviceAddress() : 0;
    }
} //namespace vlx::engine
