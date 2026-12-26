#include "engine/geometry_buffer.hpp"

#include "vellumix/core/log.hpp"

#include <utility>

namespace vlx::engine
{
    std::shared_ptr<GeometryBuffer> GeometryBuffer::create(gpu::Device& device, size_t vertexCount, size_t indexCount)
    {
        auto vertices = gpu::Buffer::create(device, {gpu::BufferUsage::Vertex, nullptr, vertexCount * sizeof(assets::MeshVertex)});
        auto indices = gpu::Buffer::create(device, {gpu::BufferUsage::Index, nullptr, indexCount * sizeof(uint32_t)});

        if(!vertices || !indices)
        {
            VLX_ERROR("Failed to create a geometry buffer for {} vertices and {} indices", vertexCount, indexCount);
            return nullptr;
        }

        return std::shared_ptr<GeometryBuffer>(new GeometryBuffer(std::move(vertices), std::move(indices), vertexCount, indexCount));
    }

    GeometryBuffer::GeometryBuffer(std::unique_ptr<gpu::Buffer> vertices, std::unique_ptr<gpu::Buffer> indices, size_t vertexCount, size_t indexCount) : m_vertices(std::move(vertices)),
    m_indices(std::move(indices)), m_vertexCount(vertexCount), m_indexCount(indexCount)
    {

    }

    bool GeometryBuffer::fits(size_t vertexCount, size_t indexCount) const
    {
        return vertexCount <= m_vertexCount - m_usedVertices && indexCount <= m_indexCount - m_usedIndices;
    }

    std::optional<GeometryRange> GeometryBuffer::add(std::span<const assets::MeshVertex> vertices, std::span<const uint32_t> indices)
    {
        if(!fits(vertices.size(), indices.size()))
            return std::nullopt;

        if(!m_vertices->write(m_usedVertices * sizeof(assets::MeshVertex), vertices.data(), vertices.size_bytes()))
            return std::nullopt;

        if(!m_indices->write(m_usedIndices * sizeof(uint32_t), indices.data(), indices.size_bytes()))
            return std::nullopt;

        const GeometryRange range{static_cast<uint32_t>(m_usedVertices), static_cast<uint32_t>(m_usedIndices)};

        m_usedVertices += vertices.size();
        m_usedIndices += indices.size();
        return range;
    }

    void GeometryBuffer::bind(gpu::CommandList& commands) const
    {
        commands.bindVertexBuffer(*m_vertices);
        commands.bindIndexBuffer(*m_indices);
    }
} //namespace vlx::engine
