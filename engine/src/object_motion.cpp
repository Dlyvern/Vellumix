#include "object_motion.hpp"

#include "vellumix/gpu/shader_file.hpp"

#include <cstddef>
#include <cstring>
#include <vector>

namespace vlx::engine
{
    std::unique_ptr<ObjectMotion> ObjectMotion::create(gpu::Format depthFormat)
    {
        constexpr float k_depthBias = -2.0f;
        constexpr uint32_t k_normalLocation = 1;

        auto objectMotion = std::unique_ptr<ObjectMotion>(new ObjectMotion());

        gpu::GraphicsPipelineDesc& opaque = objectMotion->m_pipelines.opaque;
        opaque = makeMeshPipeline();
        opaque.vertexShader = gpu::loadSpirv(VLX_SHADER_DIR "/object_motion.vert.spv");
        opaque.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/object_motion.frag.spv");
        opaque.colorFormat = gpu::Format::RG16Sfloat;
        opaque.depthFormat = depthFormat;
        opaque.depthWrite = false;
        opaque.depthBiasConstant = k_depthBias;
        std::erase_if(opaque.vertexAttributes, [](const gpu::VertexAttribute& attribute) { return attribute.location == k_normalLocation; });

        if(opaque.vertexShader.empty() || opaque.fragmentShader.empty())
            return nullptr;

        gpu::GraphicsPipelineDesc& masked = objectMotion->m_pipelines.masked;
        masked = opaque;
        masked.cullMode = gpu::CullMode::None;
        masked.constants = {{k_alphaMaskConstant, 1}};

        return objectMotion;
    }

    void ObjectMotion::setViewProjection(const math::Mat4& viewProjection)
    {
        m_previousViewProjection = m_viewProjection;
        m_viewProjection = viewProjection;
    }

    void ObjectMotion::draw(gpu::CommandList& commands, const RenderScene& scene, const GpuDrawList& drawList, uint32_t view, const math::Mat4& jitteredViewProjection) const
    {
        static_assert(offsetof(MotionGpuData, previousObjects) == 128, "MotionGpuData must match the MotionData block in object_motion.vert");

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(MotionGpuData), 16);

        if(!memory.valid())
            return;

        const MotionGpuData data{m_viewProjection, m_previousViewProjection, scene.getPreviousObjectsAddress()};
        std::memcpy(memory.data, &data, sizeof(data));

        drawList.record(commands, scene, view, jitteredViewProjection, m_pipelines, memory.deviceAddress);
    }
} //namespace vlx::engine
