#include "draw_list.hpp"

#include "engine/assets/model_data.hpp"

#include "vellumix/gpu/shader_file.hpp"

#include <cstddef>

namespace vlx::engine
{
    static_assert(offsetof(MeshPushConstants, materials) == 72 && offsetof(MeshPushConstants, scene) == 80 && offsetof(MeshPushConstants, instances) == 88, "MeshPushConstants must match the shader push block");

    gpu::GraphicsPipelineDesc makeMeshPipeline()
    {
        using Vertex = assets::MeshVertex;

        gpu::GraphicsPipelineDesc desc;
        desc.vertexShader = gpu::loadSpirv(VLX_SHADER_DIR "/static_mesh.vert.spv");
        desc.cullMode = gpu::CullMode::Back;
        desc.vertexStride = sizeof(Vertex);
        desc.vertexAttributes =
        {
            {0, gpu::VertexFormat::Float3, offsetof(Vertex, position)},
            {1, gpu::VertexFormat::Float3, offsetof(Vertex, normal)},
            {2, gpu::VertexFormat::Float2, offsetof(Vertex, uv)},
        };

        return desc;
    }
} //namespace vlx::engine
