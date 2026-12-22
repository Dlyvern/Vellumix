#ifndef VLX_ENGINE_COMPONENTS_STATIC_MESH_HPP
#define VLX_ENGINE_COMPONENTS_STATIC_MESH_HPP

#include "vellumix/gpu/buffer.hpp"

namespace vlx::engine::components
{
    class StaticMesh
    {
    public:
        gpu::Buffer* vertexBuffer{nullptr};
        gpu::Buffer* indexBuffer{nullptr};
        uint32_t indexCount{0};
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_STATIC_MESH_HPP