#ifndef VLX_GPU_PIPELINE_HPP
#define VLX_GPU_PIPELINE_HPP

#include "vellumix/core/handle.hpp"

#include "format.hpp"
#include "shader.hpp"
#include "vertex.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace vlx::gpu
{
    using PipelineHandle = core::Handle<struct PipelineTag>;

    enum class CullMode
    {
        None,
        Back,
        Front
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
        Additive,
        Tinted,
        AdditiveHighestAlpha
    };

    enum class PipelinePriority
    {
        Normal,
        High
    };

    struct SpecializationConstant
    {
        uint32_t id{0};
        uint32_t value{0};

        bool operator==(const SpecializationConstant&) const = default;
    };

    struct GraphicsPipelineDesc
    {
        Shader vertexShader;
        Shader fragmentShader;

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

        bool uses(const Shader& shader) const;

        bool operator==(const GraphicsPipelineDesc&) const = default;
    };

    struct ComputePipelineDesc
    {
        Shader shader;
        std::vector<SpecializationConstant> constants;

        bool uses(const Shader& other) const;

        bool operator==(const ComputePipelineDesc&) const = default;
    };

} //namespace vlx::gpu

template <>
struct std::hash<vlx::gpu::GraphicsPipelineDesc>
{
    size_t operator()(const vlx::gpu::GraphicsPipelineDesc& desc) const noexcept;
};

template <>
struct std::hash<vlx::gpu::ComputePipelineDesc>
{
    size_t operator()(const vlx::gpu::ComputePipelineDesc& desc) const noexcept;
};

#endif //VLX_GPU_PIPELINE_HPP
