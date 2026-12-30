#include "shadow_receivers.hpp"

#include "vellumix/gpu/shader_file.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace vlx::engine
{
    struct ShadowReceivers::GpuData
    {
        math::Vec3 cameraPosition{0.0f};
        float depthError{0.0f};
        math::Vec3 cameraForward{0.0f, 0.0f, -1.0f};
        uint32_t depthTexture{0};
        math::Vec3 cameraRight{1.0f, 0.0f, 0.0f};
        uint32_t tilesPerSide{0};
        math::Vec3 cameraUp{0.0f, 1.0f, 0.0f};
        uint32_t tilesPerCascade{0};
        math::Vec2 projectionScale{1.0f};
        math::Vec2 projectionDepth{0.0f};
        math::Vec2 jitter{0.0f};
        int32_t width{0};
        int32_t height{0};
        uint64_t shadows{0};
        uint64_t tiles{0};
    };

    struct ShadowReceivers::LevelPushConstants
    {
        uint64_t tiles{0};
        uint32_t tilesPerSide{0};
        uint32_t tilesPerCascade{0};
        uint32_t level{0};
    };

    std::unique_ptr<ShadowReceivers> ShadowReceivers::create(gpu::Device& device)
    {
        auto receivers = std::unique_ptr<ShadowReceivers>(new ShadowReceivers(device));
        receivers->m_findPipeline.shader = gpu::loadShader("shadow_receivers.comp");
        receivers->m_levelPipeline.shader = gpu::loadShader("shadow_receiver_levels.comp");

        if(receivers->m_findPipeline.shader.empty() || receivers->m_levelPipeline.shader.empty())
            return nullptr;

        return receivers;
    }

    void ShadowReceivers::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_findPipeline);
        device.preparePipeline(m_levelPipeline);
    }

    ShadowReceivers::ShadowReceivers(gpu::Device& device) : m_device(device)
    {

    }

    bool ShadowReceivers::find(gpu::CommandList& commands, const Camera& camera, const SceneDepth& depth, uint64_t shadowData, uint32_t resolution, uint32_t cascadeCount)
    {
        static_assert(offsetof(GpuData, projectionScale) == 64 && offsetof(GpuData, jitter) == 80 && offsetof(GpuData, width) == 88 && offsetof(GpuData, shadows) == 96 && sizeof(GpuData) == 112, "GpuData must match the ReceiverData block in shadow_receivers.comp");

        m_resolution = resolution;
        m_tilesPerSide = std::bit_ceil((resolution + k_texelsPerTile - 1) / k_texelsPerTile);
        m_tilesPerCascade = (4 * m_tilesPerSide * m_tilesPerSide - 1) / 3;

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(GpuData), 16);

        if(!memory.valid() || !reserve(uint64_t(m_tilesPerCascade) * cascadeCount * sizeof(uint32_t)))
            return false;

        const math::Mat4 projection = camera.getProjectionMatrix();

        GpuData data;
        data.cameraPosition = camera.getPosition();
        data.depthError = k_depthRounding / std::abs(projection[3][2]);
        data.cameraForward = camera.getForward();
        data.depthTexture = depth.texture;
        data.cameraRight = camera.getRight();
        data.tilesPerSide = m_tilesPerSide;
        data.cameraUp = camera.getUp();
        data.tilesPerCascade = m_tilesPerCascade;
        data.projectionScale = {projection[0][0], projection[1][1]};
        data.projectionDepth = {projection[2][2], projection[3][2]};
        data.jitter = depth.jitter;
        data.width = static_cast<int32_t>(depth.extent.width);
        data.height = static_cast<int32_t>(depth.extent.height);
        data.shadows = shadowData;
        data.tiles = m_buffer->getDeviceAddress();
        std::memcpy(memory.data, &data, sizeof(data));

        commands.bindPipeline(m_levelPipeline);
        writeLevel(commands, 0, cascadeCount);

        commands.transition(*m_buffer, gpu::BufferState::ComputeWrite);
        commands.bindPipeline(m_findPipeline);
        commands.pushConstants(&memory.deviceAddress, sizeof(memory.deviceAddress));
        commands.dispatch((depth.extent.width + k_groupSize - 1) / k_groupSize, (depth.extent.height + k_groupSize - 1) / k_groupSize);

        commands.bindPipeline(m_levelPipeline);

        for(uint32_t level = 1; m_tilesPerSide >> level > 0; ++level)
            writeLevel(commands, level, cascadeCount);

        commands.transition(*m_buffer, gpu::BufferState::Read);
        return true;
    }

    void ShadowReceivers::writeLevel(gpu::CommandList& commands, uint32_t level, uint32_t cascadeCount) const
    {
        const uint32_t groups = ((m_tilesPerSide >> level) + k_groupSize - 1) / k_groupSize;
        const LevelPushConstants push{m_buffer->getDeviceAddress(), m_tilesPerSide, m_tilesPerCascade, level};

        commands.transition(*m_buffer, gpu::BufferState::ComputeWrite);
        commands.pushConstants(&push, sizeof(push));
        commands.dispatch(groups, groups, cascadeCount);
    }

    ReceiverMap ShadowReceivers::getMap(uint32_t cascade, const math::Mat4& cascadeMatrix, float spreadTexels) const
    {
        const float tilesPerUnit = 0.5f * static_cast<float>(m_resolution) / static_cast<float>(k_texelsPerTile);
        const math::Mat4 rows = math::transpose(cascadeMatrix);
        const math::Vec4 center(0.0f, 0.0f, 0.0f, tilesPerUnit);

        ReceiverMap map;
        map.toTiles = {rows[0] * tilesPerUnit + center, rows[1] * tilesPerUnit + center, rows[2]};
        map.tiles = m_buffer->getDeviceAddress() + uint64_t(cascade) * m_tilesPerCascade * sizeof(uint32_t);
        map.tilesPerSide = m_tilesPerSide;
        map.spread = spreadTexels / static_cast<float>(k_texelsPerTile);
        return map;
    }

    bool ShadowReceivers::reserve(uint64_t size)
    {
        if(size == m_bufferSize)
            return true;

        m_buffer = gpu::Buffer::create(m_device, {gpu::BufferUsage::Storage, nullptr, size});
        m_bufferSize = m_buffer ? size : 0;
        return m_buffer != nullptr;
    }
} //namespace vlx::engine
