#ifndef VLX_GPU_PIPELINE_HPP
#define VLX_GPU_PIPELINE_HPP

#include "vellumix/core/handle.hpp"

#include "format.hpp"
#include "vertex.hpp"

#include <cstdint>
#include <vector>

namespace vlx::gpu
{
    using PipelineHandle = core::Handle<struct PipelineTag>;

    enum class CullMode
    {
        None,
        Back
    };

    enum class FrontFace
    {
        CounterClockwise,
        Clockwise
    };

    enum class BlendMode
    {
        Opaque,
        Alpha,
        Premultiplied,
        Additive
    };

    struct SpecializationConstant
    {
        uint32_t id{0};
        uint32_t value{0};

        bool operator==(const SpecializationConstant&) const = default;
    };

    struct GraphicsPipelineDesc
    {
        std::vector<uint32_t> vertexShader;
        std::vector<uint32_t> fragmentShader;
        
        uint32_t vertexStride{0};
        std::vector<VertexAttribute> vertexAttributes;

        Format colorFormat{Format::Undefined};
        std::vector<Format> extraColorFormats;

        //Undefined == no depth
        Format depthFormat{Format::Undefined};
        CullMode cullMode{CullMode::None};

        BlendMode blendMode{BlendMode::Opaque};
        bool depthTest{true};
        bool depthWrite{true};
        bool depthClamp{false};
        float depthBiasConstant{0.0f};
        float depthBiasSlope{0.0f};

        std::vector<SpecializationConstant> constants;

        bool operator==(const GraphicsPipelineDesc&) const = default;
    };

    struct ComputePipelineDesc
    {
        std::vector<uint32_t> shader;
        std::vector<SpecializationConstant> constants;

        bool operator==(const ComputePipelineDesc&) const = default;
    };

} //namespace vlx::gpu

#endif //VLX_GPU_PIPELINE_HPP
