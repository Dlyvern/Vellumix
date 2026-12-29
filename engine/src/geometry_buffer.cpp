#include "engine/geometry_buffer.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <span>
#include <utility>

namespace vlx::engine
{
    GeometrySize& GeometrySize::operator+=(const GeometrySize& other)
    {
        vertices += other.vertices;
        indexWords += other.indexWords;
        groups += other.groups;
        return *this;
    }

    GeometrySize& GeometrySize::operator-=(const GeometrySize& other)
    {
        vertices -= other.vertices;
        indexWords -= other.indexWords;
        groups -= other.groups;
        return *this;
    }

    GeometrySize GeometrySize::clamp(const GeometrySize& smallest, const GeometrySize& largest) const
    {
        return {std::clamp(vertices, smallest.vertices, largest.vertices), std::clamp(indexWords, smallest.indexWords, largest.indexWords), std::clamp(groups, smallest.groups, largest.groups)};
    }

    uint64_t GeometrySize::getBytes() const
    {
        return vertices * sizeof(assets::PackedVertex) + indexWords * sizeof(uint32_t) + groups * sizeof(assets::TriangleGroup);
    }

    gpu::BufferDesc GeometrySize::getVertexBuffer() const
    {
        return {gpu::BufferUsage::Vertex, nullptr, vertices * sizeof(assets::PackedVertex)};
    }

    gpu::BufferDesc GeometrySize::getIndexBuffer() const
    {
        return {gpu::BufferUsage::Index, nullptr, indexWords * sizeof(uint32_t)};
    }

    gpu::BufferDesc GeometrySize::getGroupBuffer() const
    {
        return {gpu::BufferUsage::Storage, nullptr, groups * sizeof(assets::TriangleGroup)};
    }

    GeometryMemory GeometryMemory::create(gpu::Device& device, const GeometrySize& size)
    {
        return {size, gpu::BufferMemory::create(device, size.getVertexBuffer()), gpu::BufferMemory::create(device, size.getIndexBuffer()), gpu::BufferMemory::create(device, size.getGroupBuffer())};
    }

    std::shared_ptr<GeometryBuffer> GeometryBuffer::create(gpu::Device& device, const GeometrySize& size)
    {
        return create(device, GeometryMemory{.size = size});
    }

    std::shared_ptr<GeometryBuffer> GeometryBuffer::create(gpu::Device& device, GeometryMemory memory)
    {
        const GeometrySize& size = memory.size;

        auto buffer = std::shared_ptr<GeometryBuffer>(new GeometryBuffer());
        buffer->m_vertices = gpu::Buffer::create(device, size.getVertexBuffer(), std::move(memory.vertices));
        buffer->m_indices = gpu::Buffer::create(device, size.getIndexBuffer(), std::move(memory.indices));
        buffer->m_groups = gpu::Buffer::create(device, size.getGroupBuffer(), std::move(memory.groups));
        buffer->m_vertexRanges = gpu::RangeAllocator::create(device, size.vertices);
        buffer->m_indexRanges = gpu::RangeAllocator::create(device, size.indexWords);
        buffer->m_groupRanges = gpu::RangeAllocator::create(device, size.groups);

        if(!buffer->m_vertices || !buffer->m_indices || !buffer->m_groups || !buffer->m_vertexRanges || !buffer->m_indexRanges || !buffer->m_groupRanges)
        {
            VLX_ERROR("Failed to create a geometry buffer for {} vertices, {:.1f} MB of indices and {} triangle groups", size.vertices, size.indexWords * sizeof(uint32_t) / (1024.0 * 1024.0), size.groups);
            return nullptr;
        }

        return buffer;
    }

    bool GeometryBuffer::hasRoom(const GeometrySize& size) const
    {
        return size.vertices <= m_vertexRanges->getFreeSize() && size.indexWords <= m_indexRanges->getFreeSize() && size.groups <= m_groupRanges->getFreeSize();
    }

    std::optional<GeometryRange> GeometryBuffer::allocate(const GeometrySize& size)
    {
        std::optional<gpu::Range> vertices = m_vertexRanges->allocate(size.vertices);
        std::optional<gpu::Range> indexWords = m_indexRanges->allocate(size.indexWords);
        std::optional<gpu::Range> groups = m_groupRanges->allocate(size.groups);

        if(!vertices || !indexWords || !groups)
            return std::nullopt;

        return GeometryRange{std::move(*vertices), std::move(*indexWords), std::move(*groups)};
    }

    bool GeometryBuffer::write(const GeometryRange& range, const assets::PackedMesh& mesh, uint64_t firstByte, uint64_t byteCount)
    {
        static_assert(sizeof(assets::PackedVertex) == 20, "PackedVertex must have no padding, the shaders read it with packed_vertex.glsl");
        static_assert(sizeof(assets::TriangleGroup) == 28, "TriangleGroup must match the TriangleGroup struct in cull_data.glsl");

        const auto writePart = [&firstByte, &byteCount](gpu::Buffer& buffer, uint64_t offset, std::span<const std::byte> data)
        {
            const uint64_t skipped = std::min<uint64_t>(firstByte, data.size());
            const uint64_t count = std::min<uint64_t>(byteCount, data.size() - skipped);

            firstByte -= skipped;
            byteCount -= count;
            return count == 0 || buffer.write(offset + skipped, data.data() + skipped, count);
        };

        return writePart(*m_vertices, range.vertices.getOffset() * sizeof(assets::PackedVertex), std::as_bytes(std::span(mesh.vertices)))
            && writePart(*m_indices, range.indexWords.getOffset() * sizeof(uint32_t), std::as_bytes(std::span(mesh.indexWords)))
            && writePart(*m_groups, range.groups.getOffset() * sizeof(assets::TriangleGroup), std::as_bytes(std::span(mesh.groups)));
    }

    void GeometryBuffer::bind(gpu::CommandList& commands, gpu::IndexType indexType) const
    {
        commands.bindVertexBuffer(*m_vertices);
        commands.bindIndexBuffer(*m_indices, indexType);
    }

    uint64_t GeometryBuffer::getGroupsAddress() const
    {
        return m_groups->getDeviceAddress();
    }
} //namespace vlx::engine
