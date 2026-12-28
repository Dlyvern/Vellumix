#ifndef VLX_GPU_VERTEX_HPP
#define VLX_GPU_VERTEX_HPP

#include <cstdint>

namespace vlx::gpu
{
    enum class VertexFormat 
    {
        Float2,
        Float3,
        Float4,
        UByte4Norm,
        UInt3
    };

    struct VertexAttribute
    {
        uint32_t location{0};
        VertexFormat format{VertexFormat::Float3};
        uint32_t offset{0};

        bool operator==(const VertexAttribute&) const = default;
    };

} //namespace vlx::gpu

#endif //VLX_GPU_VERTEX_HPP