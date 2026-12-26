#ifndef VLX_ENGINE_GPU_DRAW_LIST_HPP
#define VLX_ENGINE_GPU_DRAW_LIST_HPP

#include "draw_list.hpp"
#include "render_scene.hpp"

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/math/frustum.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace vlx::engine
{
    enum class DrawFilter : uint32_t
    {
        Everything,
        LightBlockers,
        MovedObjects
    };

    struct DetailLimit
    {
        math::Vec3 viewer{0.0f};
        float errorPerMetre{0.0f};
        float error{0.0f};
    };

    class GpuDrawList
    {
    public:
        static std::unique_ptr<GpuDrawList> create(gpu::Device& device, uint64_t memoryBudget = 0);

        GpuDrawList(const GpuDrawList&) = delete;
        GpuDrawList& operator=(const GpuDrawList&) = delete;

        uint32_t getMaxViews(const RenderScene& scene) const;

        void clear();
        uint32_t addView(const math::Frustum& frustum, const DetailLimit& detail, DrawFilter filter, uint64_t counter);
        uint32_t addView(std::span<const math::Frustum> frustums, const DetailLimit& detail, DrawFilter filter, uint64_t counter);

        bool cull(gpu::CommandList& commands, const RenderScene& scene);
        bool record(gpu::CommandList& commands, const RenderScene& scene, uint32_t view, const math::Mat4& viewProjection, const MeshPipelines& pipelines, uint64_t sceneData = 0) const;

    private:
        static constexpr uint32_t k_minViews = 6;
        static constexpr uint32_t k_maxViews = 96;

        struct ViewGpuData
        {
            std::array<math::Vec4, 12> planes{};
            uint64_t counter{0};
            uint32_t planeCount{0};
            DrawFilter filter{DrawFilter::Everything};
            DetailLimit detail;
            std::array<float, 3> padding{};
        };

        struct CullGpuData
        {
            uint64_t views{0};
            uint64_t bounds{0};
            uint64_t objects{0};
            uint64_t items{0};
            uint64_t levels{0};
            uint64_t instances{0};
            uint64_t itemGroups{0};
            uint64_t commands{0};
            uint64_t masks{0};
            uint64_t counts{0};
            uint32_t itemCount{0};
            uint32_t groupCount{0};
            uint32_t batchCount{0};
            uint32_t trackedObjectCount{0};
            uint64_t previousObjects{0};
        };

        GpuDrawList(gpu::Device& device, uint64_t memoryBudget);

        static uint64_t getViewBytes(const RenderScene& scene);
        bool reserve(uint64_t size);

        gpu::Device& m_device;
        uint64_t m_memoryBudget{0};
        gpu::ComputePipelineDesc m_cullPipeline;
        gpu::ComputePipelineDesc m_commandPipeline;
        std::vector<ViewGpuData> m_views;
        std::unique_ptr<gpu::Buffer> m_buffer;
        uint64_t m_bufferSize{0};
        uint64_t m_countsOffset{0};
        bool m_culled{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_GPU_DRAW_LIST_HPP
