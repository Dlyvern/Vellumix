#ifndef VLX_ENGINE_DRAW_LIST_HPP
#define VLX_ENGINE_DRAW_LIST_HPP

#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>

namespace vlx::engine
{
    constexpr uint32_t k_alphaMaskConstant = 0;
    constexpr uint32_t k_subsurfaceConstant = 1;
    constexpr uint32_t k_swayConstant = 2;
    constexpr uint32_t k_translucentConstant = 3;
    constexpr uint32_t k_decalConstant = 4;
    constexpr uint32_t k_groundConstant = 5;

    struct MeshPipelines
    {
        gpu::GraphicsPipelineDesc opaque;
        gpu::GraphicsPipelineDesc masked;
        gpu::GraphicsPipelineDesc subsurface;
        gpu::GraphicsPipelineDesc maskedSubsurface;
        gpu::GraphicsPipelineDesc swayingOpaque;
        gpu::GraphicsPipelineDesc swayingMasked;
        gpu::GraphicsPipelineDesc swayingSubsurface;
        gpu::GraphicsPipelineDesc swayingMaskedSubsurface;
        gpu::GraphicsPipelineDesc ground;
        gpu::GraphicsPipelineDesc maskedGround;
        gpu::GraphicsPipelineDesc subsurfaceGround;
        gpu::GraphicsPipelineDesc maskedSubsurfaceGround;

        void addSwaying();
        void addGround();
        void setFragmentShader(const gpu::Shader& shader);
        const gpu::GraphicsPipelineDesc& get(bool isMasked, bool hasSubsurface, bool sways, bool isGround) const;
    };

    struct MeshPushConstants
    {
        math::Mat4 viewProjection{1.0f};
        uint64_t objects{0};
        uint64_t materials{0};
        uint64_t scene{0};
        uint64_t instances{0};
        uint64_t wind{0};
    };

    struct CutOutPushConstants
    {
        MeshPushConstants mesh;
        uint64_t boxValues{0};
        math::Vec3 viewer{0.0f};
        float materialTime{0.0f};
    };

    gpu::GraphicsPipelineDesc makeMeshPipeline();
} //namespace vlx::engine

#endif //VLX_ENGINE_DRAW_LIST_HPP
