#ifndef VLX_ENGINE_GEOMETRY_BUFFER_HPP
#define VLX_ENGINE_GEOMETRY_BUFFER_HPP

#include "engine/assets/model_data.hpp"

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace vlx::engine
{
    struct GeometryRange
    {
        uint32_t firstVertex{0};
        uint32_t firstIndex{0};
    };

    class GeometryBuffer
    {
    public:
        static std::shared_ptr<GeometryBuffer> create(gpu::Device& device, size_t vertexCount, size_t indexCount);

        GeometryBuffer(const GeometryBuffer&) = delete;
        GeometryBuffer& operator=(const GeometryBuffer&) = delete;

        bool fits(size_t vertexCount, size_t indexCount) const;
        std::optional<GeometryRange> add(std::span<const assets::MeshVertex> vertices, std::span<const uint32_t> indices);

        void bind(gpu::CommandList& commands) const;

    private:
        GeometryBuffer(std::unique_ptr<gpu::Buffer> vertices, std::unique_ptr<gpu::Buffer> indices, size_t vertexCount, size_t indexCount);

        std::unique_ptr<gpu::Buffer> m_vertices;
        std::unique_ptr<gpu::Buffer> m_indices;
        size_t m_vertexCount{0};
        size_t m_indexCount{0};
        size_t m_usedVertices{0};
        size_t m_usedIndices{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_GEOMETRY_BUFFER_HPP
