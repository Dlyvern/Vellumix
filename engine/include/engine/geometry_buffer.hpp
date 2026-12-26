#ifndef VLX_ENGINE_GEOMETRY_BUFFER_HPP
#define VLX_ENGINE_GEOMETRY_BUFFER_HPP

#include "engine/assets/model_data.hpp"

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/range_allocator.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace vlx::engine
{
    struct GeometryRange
    {
        gpu::Range vertices;
        gpu::Range indices;

        uint32_t getFirstVertex() const { return static_cast<uint32_t>(vertices.getOffset()); }
        uint32_t getFirstIndex() const { return static_cast<uint32_t>(indices.getOffset()); }
    };

    class GeometryBuffer
    {
    public:
        static std::shared_ptr<GeometryBuffer> create(gpu::Device& device, size_t vertexCount, size_t indexCount);
        static uint64_t getMemorySize(size_t vertexCount, size_t indexCount);

        GeometryBuffer(const GeometryBuffer&) = delete;
        GeometryBuffer& operator=(const GeometryBuffer&) = delete;

        bool hasRoom(size_t vertexCount, size_t indexCount) const;
        std::optional<GeometryRange> allocate(size_t vertexCount, size_t indexCount);
        bool write(const GeometryRange& range, std::span<const assets::MeshVertex> vertices, std::span<const uint32_t> indices);

        void bind(gpu::CommandList& commands) const;

    private:
        GeometryBuffer() = default;

        std::unique_ptr<gpu::Buffer> m_vertices;
        std::unique_ptr<gpu::Buffer> m_indices;
        std::unique_ptr<gpu::RangeAllocator> m_vertexRanges;
        std::unique_ptr<gpu::RangeAllocator> m_indexRanges;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_GEOMETRY_BUFFER_HPP
