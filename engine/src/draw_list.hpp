#ifndef VLX_ENGINE_DRAW_LIST_HPP
#define VLX_ENGINE_DRAW_LIST_HPP

#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>

namespace vlx::engine
{
    constexpr uint32_t k_alphaMaskConstant = 0;

    struct MeshPipelines
    {
        gpu::GraphicsPipelineDesc opaque;
        gpu::GraphicsPipelineDesc masked;
    };

    struct MeshPushConstants
    {
        math::Mat4 viewProjection{1.0f};
        uint64_t objects{0};
        uint64_t materials{0};
        uint64_t scene{0};
        uint64_t instances{0};
    };

    gpu::GraphicsPipelineDesc makeMeshPipeline();
} //namespace vlx::engine

#endif //VLX_ENGINE_DRAW_LIST_HPP
