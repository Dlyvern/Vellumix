#include "draw_list.hpp"

#include "engine/assets/model_data.hpp"

#include "vellumix/gpu/shader_file.hpp"

#include <cstddef>

namespace vlx::engine
{
    static_assert(offsetof(MeshPushConstants, materials) == 72 && offsetof(MeshPushConstants, scene) == 80 && offsetof(MeshPushConstants, instances) == 88 && offsetof(MeshPushConstants, wind) == 96, "MeshPushConstants must match the shader push block");

    void MeshPipelines::addSwaying()
    {
        const auto makeSwaying = [](gpu::GraphicsPipelineDesc pipeline)
        {
            pipeline.constants.push_back({k_swayConstant, 1});
            return pipeline;
        };

        swayingOpaque = makeSwaying(opaque);
        swayingMasked = makeSwaying(masked);

        if(subsurface.vertexShader.empty())
            return;

        swayingSubsurface = makeSwaying(subsurface);
        swayingMaskedSubsurface = makeSwaying(maskedSubsurface);
    }

    void MeshPipelines::addGround()
    {
        const auto makeGround = [](gpu::GraphicsPipelineDesc pipeline)
        {
            pipeline.constants.push_back({k_groundConstant, 1});
            return pipeline;
        };

        ground = makeGround(opaque);
        maskedGround = makeGround(masked);

        if(subsurface.vertexShader.empty())
            return;

        subsurfaceGround = makeGround(subsurface);
        maskedSubsurfaceGround = makeGround(maskedSubsurface);
    }

    void MeshPipelines::setFragmentShader(const gpu::Shader& shader)
    {
        for(gpu::GraphicsPipelineDesc* pipeline : {&opaque, &masked, &subsurface, &maskedSubsurface, &swayingOpaque, &swayingMasked, &swayingSubsurface, &swayingMaskedSubsurface, &ground, &maskedGround, &subsurfaceGround, &maskedSubsurfaceGround})
        {
            if(!pipeline->fragmentShader.empty())
                pipeline->fragmentShader = shader;
        }
    }

    const gpu::GraphicsPipelineDesc& MeshPipelines::get(bool isMasked, bool hasSubsurface, bool sways, bool isGround) const
    {
        const bool usesSubsurface = hasSubsurface && !subsurface.vertexShader.empty();
        const bool usesSway = sways && !swayingOpaque.vertexShader.empty();
        const bool usesGround = isGround && !ground.vertexShader.empty();

        if(usesGround && usesSubsurface)
            return isMasked ? maskedSubsurfaceGround : subsurfaceGround;

        if(usesGround)
            return isMasked ? maskedGround : ground;

        if(usesSway && usesSubsurface)
            return isMasked ? swayingMaskedSubsurface : swayingSubsurface;

        if(usesSway)
            return isMasked ? swayingMasked : swayingOpaque;

        if(usesSubsurface)
            return isMasked ? maskedSubsurface : subsurface;

        return isMasked ? masked : opaque;
    }

    gpu::GraphicsPipelineDesc makeMeshPipeline()
    {
        using Vertex = assets::PackedVertex;

        gpu::GraphicsPipelineDesc desc;
        desc.vertexShader = gpu::loadShader("static_mesh.vert");
        desc.cullMode = gpu::CullMode::Back;
        desc.vertexStride = sizeof(Vertex);
        desc.vertexAttributes =
        {
            {0, gpu::VertexFormat::UInt3, offsetof(Vertex, positionAndNormal)},
            {1, gpu::VertexFormat::Float2, offsetof(Vertex, uv)},
        };

        return desc;
    }
} //namespace vlx::engine
