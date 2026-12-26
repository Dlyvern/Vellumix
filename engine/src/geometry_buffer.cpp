#include "engine/geometry_buffer.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <utility>

namespace vlx::engine
{
    GeometrySize& GeometrySize::operator+=(const GeometrySize& other)
    {
        vertices += other.vertices;
        indices += other.indices;
        groups += other.groups;
        return *this;
    }

    GeometrySize& GeometrySize::operator-=(const GeometrySize& other)
    {
        vertices -= other.vertices;
        indices -= other.indices;
        groups -= other.groups;
        return *this;
    }

    GeometrySize GeometrySize::clamp(const GeometrySize& smallest, const GeometrySize& largest) const
    {
        return {std::clamp(vertices, smallest.vertices, largest.vertices), std::clamp(indices, smallest.indices, largest.indices), std::clamp(groups, smallest.groups, largest.groups)};
    }

    uint64_t GeometrySize::getBytes() const
    {
        return vertices * sizeof(assets::MeshVertex) + indices * sizeof(uint32_t) + groups * sizeof(assets::TriangleGroup);
    }

    std::shared_ptr<GeometryBuffer> GeometryBuffer::create(gpu::Device& device, const GeometrySize& size)
    {
        auto buffer = std::shared_ptr<GeometryBuffer>(new GeometryBuffer());
        buffer->m_vertices = gpu::Buffer::create(device, {gpu::BufferUsage::Vertex, nullptr, size.vertices * sizeof(assets::MeshVertex)});
        buffer->m_indices = gpu::Buffer::create(device, {gpu::BufferUsage::Index, nullptr, size.indices * sizeof(uint32_t)});
        buffer->m_groups = gpu::Buffer::create(device, {gpu::BufferUsage::Storage, nullptr, size.groups * sizeof(assets::TriangleGroup)});
        buffer->m_vertexRanges = gpu::RangeAllocator::create(device, size.vertices);
        buffer->m_indexRanges = gpu::RangeAllocator::create(device, size.indices);
        buffer->m_groupRanges = gpu::RangeAllocator::create(device, size.groups);

        if(!buffer->m_vertices || !buffer->m_indices || !buffer->m_groups || !buffer->m_vertexRanges || !buffer->m_indexRanges || !buffer->m_groupRanges)
        {
            VLX_ERROR("Failed to create a geometry buffer for {} vertices, {} indices and {} triangle groups", size.vertices, size.indices, size.groups);
            return nullptr;
        }

        return buffer;
    }

    bool GeometryBuffer::hasRoom(const GeometrySize& size) const
    {
        return size.vertices <= m_vertexRanges->getFreeSize() && size.indices <= m_indexRanges->getFreeSize() && size.groups <= m_groupRanges->getFreeSize();
    }

    std::optional<GeometryRange> GeometryBuffer::allocate(const GeometrySize& size)
    {
        std::optional<gpu::Range> vertices = m_vertexRanges->allocate(size.vertices);
        std::optional<gpu::Range> indices = m_indexRanges->allocate(size.indices);
        std::optional<gpu::Range> groups = m_groupRanges->allocate(size.groups);

        if(!vertices || !indices || !groups)
            return std::nullopt;

        return GeometryRange{std::move(*vertices), std::move(*indices), std::move(*groups)};
    }

    bool GeometryBuffer::write(const GeometryRange& range, const assets::MeshData& mesh)
    {
        static_assert(sizeof(assets::TriangleGroup) == 28, "TriangleGroup must match the TriangleGroup struct in cull_data.glsl");

        return m_vertices->write(range.vertices.getOffset() * sizeof(assets::MeshVertex), mesh.vertices.data(), mesh.vertices.size() * sizeof(assets::MeshVertex))
            && m_indices->write(range.indices.getOffset() * sizeof(uint32_t), mesh.indices.data(), mesh.indices.size() * sizeof(uint32_t))
            && m_groups->write(range.groups.getOffset() * sizeof(assets::TriangleGroup), mesh.groups.data(), mesh.groups.size() * sizeof(assets::TriangleGroup));
    }

    void GeometryBuffer::bind(gpu::CommandList& commands) const
    {
        commands.bindVertexBuffer(*m_vertices);
        commands.bindIndexBuffer(*m_indices);
    }

    uint64_t GeometryBuffer::getGroupsAddress() const
    {
        return m_groups->getDeviceAddress();
    }
} //namespace vlx::engine
