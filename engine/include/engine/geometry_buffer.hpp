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

namespace vlx::engine
{
    struct GeometrySize
    {
        size_t vertices{0};
        size_t indexWords{0};
        size_t groups{0};

        static GeometrySize of(const assets::PackedMesh& mesh) { return {mesh.vertices.size(), mesh.indexWords.size(), mesh.groups.size()}; }

        GeometrySize& operator+=(const GeometrySize& other);
        GeometrySize& operator-=(const GeometrySize& other);

        GeometrySize clamp(const GeometrySize& smallest, const GeometrySize& largest) const;
        uint64_t getBytes() const;

        gpu::BufferDesc getVertexBuffer() const;
        gpu::BufferDesc getIndexBuffer() const;
        gpu::BufferDesc getGroupBuffer() const;
    };

    struct GeometryRange
    {
        gpu::Range vertices;
        gpu::Range indexWords;
        gpu::Range groups;

        uint32_t getFirstVertex() const { return static_cast<uint32_t>(vertices.getOffset()); }
        uint32_t getFirstIndexWord() const { return static_cast<uint32_t>(indexWords.getOffset()); }
        uint32_t getFirstGroup() const { return static_cast<uint32_t>(groups.getOffset()); }
    };

    struct GeometryMemory
    {
        GeometrySize size;
        std::unique_ptr<gpu::BufferMemory> vertices;
        std::unique_ptr<gpu::BufferMemory> indices;
        std::unique_ptr<gpu::BufferMemory> groups;

        static GeometryMemory create(gpu::Device& device, const GeometrySize& size);
    };

    class GeometryBuffer
    {
    public:
        static std::shared_ptr<GeometryBuffer> create(gpu::Device& device, const GeometrySize& size);
        static std::shared_ptr<GeometryBuffer> create(gpu::Device& device, GeometryMemory memory);

        GeometryBuffer(const GeometryBuffer&) = delete;
        GeometryBuffer& operator=(const GeometryBuffer&) = delete;

        bool hasRoom(const GeometrySize& size) const;
        std::optional<GeometryRange> allocate(const GeometrySize& size);
        bool write(const GeometryRange& range, const assets::PackedMesh& mesh, uint64_t firstByte = 0, uint64_t byteCount = UINT64_MAX);

        void bind(gpu::CommandList& commands, gpu::IndexType indexType) const;
        uint64_t getGroupsAddress() const;

    private:
        GeometryBuffer() = default;

        std::unique_ptr<gpu::Buffer> m_vertices;
        std::unique_ptr<gpu::Buffer> m_indices;
        std::unique_ptr<gpu::Buffer> m_groups;
        std::unique_ptr<gpu::RangeAllocator> m_vertexRanges;
        std::unique_ptr<gpu::RangeAllocator> m_indexRanges;
        std::unique_ptr<gpu::RangeAllocator> m_groupRanges;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_GEOMETRY_BUFFER_HPP
