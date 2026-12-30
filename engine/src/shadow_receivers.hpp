#ifndef VLX_ENGINE_SHADOW_RECEIVERS_HPP
#define VLX_ENGINE_SHADOW_RECEIVERS_HPP

#include "receiver_map.hpp"

#include "engine/camera.hpp"

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>

namespace vlx::engine
{
    struct SceneDepth
    {
        uint32_t texture{0};
        gpu::Extent2D extent;
        math::Vec2 jitter{0.0f};
    };

    class ShadowReceivers
    {
    public:
        static std::unique_ptr<ShadowReceivers> create(gpu::Device& device);
        void preparePipelines(gpu::Device& device) const;

        ShadowReceivers(const ShadowReceivers&) = delete;
        ShadowReceivers& operator=(const ShadowReceivers&) = delete;

        bool find(gpu::CommandList& commands, const Camera& camera, const SceneDepth& depth, uint64_t shadowData, uint32_t resolution, uint32_t cascadeCount);
        ReceiverMap getMap(uint32_t cascade, const math::Mat4& cascadeMatrix, float spreadTexels) const;

    private:
        static constexpr uint32_t k_texelsPerTile = 8;
        static constexpr uint32_t k_groupSize = 8;
        static constexpr float k_depthRounding = 1e-6f;

        struct GpuData;
        struct LevelPushConstants;

        explicit ShadowReceivers(gpu::Device& device);

        bool reserve(uint64_t size);
        void writeLevel(gpu::CommandList& commands, uint32_t level, uint32_t cascadeCount) const;

        gpu::Device& m_device;
        gpu::ComputePipelineDesc m_findPipeline;
        gpu::ComputePipelineDesc m_levelPipeline;
        std::unique_ptr<gpu::Buffer> m_buffer;
        uint64_t m_bufferSize{0};
        uint32_t m_resolution{0};
        uint32_t m_tilesPerSide{0};
        uint32_t m_tilesPerCascade{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SHADOW_RECEIVERS_HPP
