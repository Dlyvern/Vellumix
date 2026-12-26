#ifndef VLX_ENGINE_GPU_DRAW_LIST_HPP
#define VLX_ENGINE_GPU_DRAW_LIST_HPP

#include "detail_limit.hpp"
#include "draw_list.hpp"
#include "receiver_map.hpp"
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

    enum class DrawUnit
    {
        WholeItems,
        TriangleGroups
    };

    class GpuDrawList
    {
    public:
        static std::unique_ptr<GpuDrawList> create(gpu::Device& device, DrawUnit unit, uint64_t memoryBudget = 0);

        GpuDrawList(const GpuDrawList&) = delete;
        GpuDrawList& operator=(const GpuDrawList&) = delete;

        uint32_t getMaxViews(const RenderScene& scene) const;

        void clear();
        uint32_t addView(const math::Frustum& frustum, const DetailLimit& detail, DrawFilter filter, uint64_t counter, const math::Vec4& eye = math::Vec4(0.0f));
        uint32_t addView(std::span<const math::Frustum> frustums, const DetailLimit& detail, DrawFilter filter, uint64_t counter, const math::Vec4& eye = math::Vec4(0.0f));
        void setReceivers(uint32_t view, const ReceiverMap& receivers);

        bool cull(gpu::CommandList& commands, const RenderScene& scene);
        bool record(gpu::CommandList& commands, const RenderScene& scene, uint32_t view, const math::Mat4& viewProjection, const MeshPipelines& pipelines, uint64_t sceneData = 0) const;

    private:
        static constexpr uint32_t k_minViews = 6;
        static constexpr uint32_t k_maxViews = 96;
        static constexpr uint32_t k_slotsPerGroup = 64;
        static constexpr uint32_t k_maxSlotsPerView = 512 * 1024;

        struct BatchSpace
        {
            uint32_t firstCommand{0};
            uint32_t commandCount{0};
            uint32_t firstSlotGroup{0};
            uint32_t slotLimit{0};
        };

        struct Space
        {
            std::vector<BatchSpace> batches;
            uint32_t commandCount{0};
            uint32_t slotGroupCount{0};
        };

        struct Offsets
        {
            uint64_t commands{0};
            uint64_t masks{0};
            uint64_t counts{0};
            uint64_t itemLevels{0};
            uint64_t slotsPerItemGroup{0};
            uint64_t visibleItems{0};
            uint64_t dispatches{0};
            uint64_t slotMasks{0};
            uint64_t commandsPerSlotGroup{0};
            uint64_t end{0};
        };

        struct ViewGpuData
        {
            std::array<math::Vec4, 12> planes{};
            uint64_t counter{0};
            uint32_t planeCount{0};
            DrawFilter filter{DrawFilter::Everything};
            DetailLimit detail;
            std::array<float, 3> padding{};
            math::Vec4 eye{0.0f};
            ReceiverMap receivers;
        };

        struct BatchGpuData
        {
            uint64_t triangleGroups{0};
            uint32_t firstItem{0};
            uint32_t firstSlotGroup{0};
            uint32_t slotLimit{0};
            uint32_t firstCommand{0};
        };

        struct VisibleItemGpuData
        {
            uint32_t item{0};
            uint32_t level{0};
            uint32_t firstSlot{0};
            uint32_t triangleGroupCount{0};
        };

        struct BatchDispatchGpuData
        {
            gpu::DispatchCommand command;
            uint32_t itemCount{0};
        };

        struct SlotMaskGpuData
        {
            uint64_t visible{0};
            uint64_t starts{0};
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
            uint64_t batches{0};
            uint64_t itemLevels{0};
            uint64_t slotsPerItemGroup{0};
            uint64_t visibleItems{0};
            uint64_t dispatches{0};
            uint64_t slotMasks{0};
            uint64_t commandsPerSlotGroup{0};
            uint32_t commandsPerView{0};
            uint32_t slotGroupsPerView{0};
            uint32_t splitsItems{0};
        };

        struct PushConstants
        {
            uint64_t cull{0};
            uint32_t view{0};
            uint32_t batch{0};
        };

        GpuDrawList(gpu::Device& device, DrawUnit unit, uint64_t memoryBudget);

        Space makeSpace(const RenderScene& scene) const;
        Offsets makeOffsets(const RenderScene& scene, const Space& space, uint64_t viewCount) const;
        bool reserve(uint64_t size);

        void startStep(gpu::CommandList& commands, const gpu::ComputePipelineDesc& pipeline, PushConstants push) const;
        void runPerBatch(gpu::CommandList& commands, const gpu::ComputePipelineDesc& pipeline, PushConstants push) const;

        gpu::Device& m_device;
        DrawUnit m_unit{DrawUnit::WholeItems};
        uint64_t m_memoryBudget{0};
        gpu::ComputePipelineDesc m_cullPipeline;
        gpu::ComputePipelineDesc m_commandPipeline;
        gpu::ComputePipelineDesc m_visibleItemPipeline;
        gpu::ComputePipelineDesc m_trianglePipeline;
        gpu::ComputePipelineDesc m_triangleCommandPipeline;
        std::vector<ViewGpuData> m_views;
        std::unique_ptr<gpu::Buffer> m_buffer;
        uint64_t m_bufferSize{0};
        Space m_space;
        Offsets m_offsets;
        bool m_culled{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_GPU_DRAW_LIST_HPP
