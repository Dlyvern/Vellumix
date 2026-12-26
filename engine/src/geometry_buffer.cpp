#include "engine/geometry_buffer.hpp"

#include "vellumix/core/log.hpp"

#include <utility>

namespace vlx::engine
{
    std::shared_ptr<GeometryBuffer> GeometryBuffer::create(gpu::Device& device, size_t vertexCount, size_t indexCount)
    {
        auto buffer = std::shared_ptr<GeometryBuffer>(new GeometryBuffer());
        buffer->m_vertices = gpu::Buffer::create(device, {gpu::BufferUsage::Vertex, nullptr, vertexCount * sizeof(assets::MeshVertex)});
        buffer->m_indices = gpu::Buffer::create(device, {gpu::BufferUsage::Index, nullptr, indexCount * sizeof(uint32_t)});
        buffer->m_vertexRanges = gpu::RangeAllocator::create(device, vertexCount);
        buffer->m_indexRanges = gpu::RangeAllocator::create(device, indexCount);

        if(!buffer->m_vertices || !buffer->m_indices || !buffer->m_vertexRanges || !buffer->m_indexRanges)
        {
            VLX_ERROR("Failed to create a geometry buffer for {} vertices and {} indices", vertexCount, indexCount);
            return nullptr;
        }

        return buffer;
    }

    uint64_t GeometryBuffer::getMemorySize(size_t vertexCount, size_t indexCount)
    {
        return vertexCount * sizeof(assets::MeshVertex) + indexCount * sizeof(uint32_t);
    }

    bool GeometryBuffer::hasRoom(size_t vertexCount, size_t indexCount) const
    {
        return vertexCount <= m_vertexRanges->getFreeSize() && indexCount <= m_indexRanges->getFreeSize();
    }

    std::optional<GeometryRange> GeometryBuffer::allocate(size_t vertexCount, size_t indexCount)
    {
        std::optional<gpu::Range> vertices = m_vertexRanges->allocate(vertexCount);
        std::optional<gpu::Range> indices = m_indexRanges->allocate(indexCount);

        if(!vertices || !indices)
            return std::nullopt;

        return GeometryRange{std::move(*vertices), std::move(*indices)};
    }

    bool GeometryBuffer::write(const GeometryRange& range, std::span<const assets::MeshVertex> vertices, std::span<const uint32_t> indices)
    {
        return m_vertices->write(range.vertices.getOffset() * sizeof(assets::MeshVertex), vertices.data(), vertices.size_bytes())
            && m_indices->write(range.indices.getOffset() * sizeof(uint32_t), indices.data(), indices.size_bytes());
    }

    void GeometryBuffer::bind(gpu::CommandList& commands) const
    {
        commands.bindVertexBuffer(*m_vertices);
        commands.bindIndexBuffer(*m_indices);
    }
} //namespace vlx::engine
