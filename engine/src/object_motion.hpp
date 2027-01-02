#ifndef VLX_ENGINE_OBJECT_MOTION_HPP
#define VLX_ENGINE_OBJECT_MOTION_HPP

#include "draw_list.hpp"
#include "gpu_draw_list.hpp"
#include "look_pipelines.hpp"
#include "program_pipelines.hpp"
#include "render_scene.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>

namespace vlx::engine
{
    class ObjectMotion
    {
    public:
        static std::unique_ptr<ObjectMotion> create(gpu::Format depthFormat);

        ObjectMotion(const ObjectMotion&) = delete;
        ObjectMotion& operator=(const ObjectMotion&) = delete;

        void addPipelines(LookPipelines& looks) const;
        void setViewProjection(const math::Mat4& viewProjection);
        uint64_t writeData(gpu::CommandList& commands, const RenderScene& scene) const;
        void draw(gpu::CommandList& commands, const RenderScene& scene, const ScenePrograms& programs, const GpuDrawList& drawList, uint32_t view, const math::Mat4& jitteredViewProjection);

    private:
        struct MotionGpuData
        {
            math::Mat4 viewProjection{1.0f};
            math::Mat4 previousViewProjection{1.0f};
            uint64_t previousObjects{0};
            uint32_t trackedObjectCount{0};
        };

        ObjectMotion() = default;

        ProgramPipelines m_pipelines;
        math::Mat4 m_viewProjection{1.0f};
        math::Mat4 m_previousViewProjection{1.0f};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_OBJECT_MOTION_HPP
