#include "object_motion.hpp"

#include "vellumix/gpu/shader_file.hpp"

#include <cstddef>
#include <cstring>
#include <utility>

namespace vlx::engine
{
    std::unique_ptr<ObjectMotion> ObjectMotion::create(gpu::Format depthFormat)
    {
        constexpr float k_depthBias = -2.0f;

        MeshPipelines pipelines;
        gpu::GraphicsPipelineDesc& opaque = pipelines.opaque;
        opaque = makeMeshPipeline();
        opaque.vertexShader = gpu::loadShader("object_motion.vert");
        opaque.fragmentShader = gpu::loadShader("object_motion.frag");
        opaque.colorFormat = gpu::Format::RG16Sfloat;
        opaque.depthFormat = depthFormat;
        opaque.depthWrite = false;
        opaque.depthBiasConstant = k_depthBias;

        if(opaque.vertexShader.empty() || opaque.fragmentShader.empty())
            return nullptr;

        pipelines.masked = opaque;
        pipelines.masked.constants = {{k_alphaMaskConstant, 1}};
        pipelines.addSwaying();

        auto objectMotion = std::unique_ptr<ObjectMotion>(new ObjectMotion());
        objectMotion->m_pipelines = {std::move(pipelines), &SceneProgram::cutOutMotion};
        return objectMotion;
    }

    void ObjectMotion::addPipelines(LookPipelines& looks) const
    {
        looks.addSolid(m_pipelines);
    }

    void ObjectMotion::setViewProjection(const math::Mat4& viewProjection)
    {
        m_previousViewProjection = m_viewProjection;
        m_viewProjection = viewProjection;
    }

    uint64_t ObjectMotion::writeData(gpu::CommandList& commands, const RenderScene& scene) const
    {
        static_assert(offsetof(MotionGpuData, previousObjects) == 128 && offsetof(MotionGpuData, trackedObjectCount) == 136, "MotionGpuData must match the MotionData block in mesh_motion.glsl");

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(MotionGpuData), 16);

        if(!memory.valid())
            return 0;

        const MotionGpuData data{m_viewProjection, m_previousViewProjection, scene.getPreviousObjectsAddress(), scene.getTrackedObjectCount()};
        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    void ObjectMotion::draw(gpu::CommandList& commands, const RenderScene& scene, const ScenePrograms& programs, const GpuDrawList& drawList, uint32_t view, const math::Mat4& jitteredViewProjection)
    {
        m_pipelines.update(scene.getBatches(), programs);

        if(const uint64_t data = writeData(commands, scene); data != 0)
            drawList.record(commands, scene, view, jitteredViewProjection, m_pipelines, data);
    }
} //namespace vlx::engine
