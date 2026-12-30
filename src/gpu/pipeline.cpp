#include "vellumix/gpu/pipeline.hpp"

#include "vellumix/core/hash.hpp"

namespace vlx::gpu
{
    static void addConstants(core::Hash& hash, const std::vector<SpecializationConstant>& constants)
    {
        hash.add(constants.size());

        for(const SpecializationConstant& constant : constants)
        {
            hash.add(constant.id);
            hash.add(constant.value);
        }
    }

    bool GraphicsPipelineDesc::uses(const Shader& shader) const
    {
        return !shader.empty() && (vertexShader == shader || fragmentShader == shader);
    }

    bool ComputePipelineDesc::uses(const Shader& other) const
    {
        return !other.empty() && shader == other;
    }
} //namespace vlx::gpu

size_t std::hash<vlx::gpu::GraphicsPipelineDesc>::operator()(const vlx::gpu::GraphicsPipelineDesc& desc) const noexcept
{
    vlx::core::Hash hash;
    hash.add(desc.vertexShader.getId());
    hash.add(desc.fragmentShader.getId());
    hash.add(desc.vertexStride);
    hash.add(desc.vertexAttributes.size());

    for(const vlx::gpu::VertexAttribute& attribute : desc.vertexAttributes)
    {
        hash.add(attribute.location);
        hash.add(static_cast<uint64_t>(attribute.format));
        hash.add(attribute.offset);
    }

    hash.add(static_cast<uint64_t>(desc.colorFormat));
    hash.add(desc.extraColorFormats.size());

    for(const vlx::gpu::Format format : desc.extraColorFormats)
        hash.add(static_cast<uint64_t>(format));

    hash.add(static_cast<uint64_t>(desc.depthFormat));
    hash.add(static_cast<uint64_t>(desc.cullMode));
    hash.add(static_cast<uint64_t>(desc.blendMode));
    hash.add(desc.depthTest);
    hash.add(desc.depthWrite);
    hash.add(desc.depthClamp);
    hash.add(std::hash<float>{}(desc.depthBiasConstant));
    hash.add(std::hash<float>{}(desc.depthBiasSlope));
    vlx::gpu::addConstants(hash, desc.constants);

    return static_cast<size_t>(hash.get());
}

size_t std::hash<vlx::gpu::ComputePipelineDesc>::operator()(const vlx::gpu::ComputePipelineDesc& desc) const noexcept
{
    vlx::core::Hash hash;
    hash.add(desc.shader.getId());
    vlx::gpu::addConstants(hash, desc.constants);

    return static_cast<size_t>(hash.get());
}
