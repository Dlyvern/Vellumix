#include "gpu_draw_list.hpp"

#include "vellumix/gpu/shader_file.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstring>

namespace vlx::engine
{
    std::unique_ptr<GpuDrawList> GpuDrawList::create(gpu::Device& device, DrawUnit unit, uint64_t memoryBudget)
    {
        auto list = std::unique_ptr<GpuDrawList>(new GpuDrawList(device, unit, memoryBudget));
        list->m_cullPipeline.shader = gpu::loadSpirv(VLX_SHADER_DIR "/cull.comp.spv");
        list->m_commandPipeline.shader = gpu::loadSpirv(VLX_SHADER_DIR "/draw_commands.comp.spv");
        list->m_visibleItemPipeline.shader = gpu::loadSpirv(VLX_SHADER_DIR "/visible_items.comp.spv");
        list->m_trianglePipeline.shader = gpu::loadSpirv(VLX_SHADER_DIR "/cull_triangles.comp.spv");
        list->m_triangleCommandPipeline.shader = gpu::loadSpirv(VLX_SHADER_DIR "/triangle_commands.comp.spv");

        for(const gpu::ComputePipelineDesc* pipeline : {&list->m_cullPipeline, &list->m_commandPipeline, &list->m_visibleItemPipeline, &list->m_trianglePipeline, &list->m_triangleCommandPipeline})
        {
            if(pipeline->shader.empty())
                return nullptr;
        }

        return list;
    }

    GpuDrawList::GpuDrawList(gpu::Device& device, DrawUnit unit, uint64_t memoryBudget) : m_device(device), m_unit(unit), m_memoryBudget(memoryBudget)
    {

    }

    GpuDrawList::Space GpuDrawList::makeSpace(const RenderScene& scene) const
    {
        const std::span<const DrawBatch> batches = scene.getBatches();

        Space space;
        space.batches.reserve(batches.size());

        if(m_unit == DrawUnit::WholeItems)
        {
            for(const DrawBatch& batch : batches)
                space.batches.push_back({.firstCommand = batch.firstItem, .commandCount = batch.itemCount});

            space.commandCount = scene.getItemCount();
            return space;
        }

        uint64_t triangleGroups = 0;

        for(const DrawBatch& batch : batches)
            triangleGroups += batch.triangleGroupCount;

        const uint64_t slots = std::min<uint64_t>(triangleGroups, k_maxSlotsPerView);

        for(const DrawBatch& batch : batches)
        {
            BatchSpace& place = space.batches.emplace_back();
            place.slotLimit = static_cast<uint32_t>(batch.triangleGroupCount * slots / std::max<uint64_t>(triangleGroups, 1));
            place.firstSlotGroup = space.slotGroupCount;
            place.firstCommand = space.commandCount;

            const uint32_t slotGroups = (place.slotLimit + batch.itemCount + k_slotsPerGroup - 1) / k_slotsPerGroup;
            place.commandCount = batch.itemCount + place.slotLimit / 2 + slotGroups;

            space.slotGroupCount += slotGroups;
            space.commandCount += place.commandCount;
        }

        return space;
    }

    GpuDrawList::Offsets GpuDrawList::makeOffsets(const RenderScene& scene, const Space& space, uint64_t viewCount) const
    {
        constexpr uint64_t k_alignment = 16;

        const uint64_t items = viewCount * scene.getItemCount();
        const uint64_t itemGroups = viewCount * scene.getItemGroupCount();
        const uint64_t batches = viewCount * space.batches.size();
        const uint64_t slotGroups = viewCount * space.slotGroupCount;

        Offsets offsets;

        const auto place = [&offsets](uint64_t size)
        {
            const uint64_t offset = offsets.end;
            offsets.end += (size + k_alignment - 1) / k_alignment * k_alignment;
            return offset;
        };

        offsets.commands = place(viewCount * space.commandCount * sizeof(gpu::DrawIndexedCommand));
        offsets.masks = place(itemGroups * sizeof(uint64_t));
        offsets.counts = place(batches * sizeof(uint32_t));

        if(m_unit == DrawUnit::WholeItems)
            return offsets;

        offsets.itemLevels = place(items * sizeof(uint32_t));
        offsets.slotsPerItemGroup = place(itemGroups * sizeof(uint32_t));
        offsets.visibleItems = place(items * sizeof(VisibleItemGpuData));
        offsets.dispatches = place(batches * sizeof(BatchDispatchGpuData));
        offsets.slotMasks = place(slotGroups * sizeof(SlotMaskGpuData));
        offsets.commandsPerSlotGroup = place(slotGroups * sizeof(uint32_t));
        return offsets;
    }

    uint32_t GpuDrawList::getMaxViews(const RenderScene& scene) const
    {
        const uint64_t fitting = m_memoryBudget / std::max<uint64_t>(makeOffsets(scene, makeSpace(scene), 1).end, 1);
        return static_cast<uint32_t>(std::clamp<uint64_t>(fitting, k_minViews, k_maxViews));
    }

    void GpuDrawList::clear()
    {
        m_views.clear();
        m_culled = false;
    }

    uint32_t GpuDrawList::addView(const math::Frustum& frustum, const DetailLimit& detail, DrawFilter filter, uint64_t counter, const math::Vec4& eye)
    {
        return addView(std::span(&frustum, 1), detail, filter, counter, eye);
    }

    uint32_t GpuDrawList::addView(std::span<const math::Frustum> frustums, const DetailLimit& detail, DrawFilter filter, uint64_t counter, const math::Vec4& eye)
    {
        assert(m_unit == DrawUnit::WholeItems || eye != math::Vec4(0.0f));

        ViewGpuData& view = m_views.emplace_back();
        view.counter = counter;
        view.filter = filter;
        view.detail = detail;
        view.eye = eye;

        for(const math::Frustum& frustum : frustums)
        {
            for(const math::Plane& plane : frustum.planes)
            {
                assert(view.planeCount < view.planes.size());
                view.planes[view.planeCount++] = math::Vec4(plane.normal, plane.distance);
            }
        }

        return static_cast<uint32_t>(m_views.size() - 1);
    }

    void GpuDrawList::setReceivers(uint32_t view, const ReceiverMap& receivers)
    {
        m_views[view].receivers = receivers;
    }

    bool GpuDrawList::cull(gpu::CommandList& commands, const RenderScene& scene)
    {
        static_assert(offsetof(ViewGpuData, counter) == 192 && offsetof(ViewGpuData, detail) == 208 && sizeof(DetailLimit) == 20 && offsetof(ViewGpuData, eye) == 240 && offsetof(ViewGpuData, receivers) == 256 && offsetof(ReceiverMap, tiles) == 48 && sizeof(ViewGpuData) == 320, "ViewGpuData must match the View struct in cull_data.glsl");
        static_assert(offsetof(CullGpuData, counts) == 72 && offsetof(CullGpuData, batchCount) == 88 && offsetof(CullGpuData, previousObjects) == 96 && offsetof(CullGpuData, commandsPerSlotGroup) == 152 && offsetof(CullGpuData, splitsItems) == 168, "CullGpuData must match the Cull block in cull_data.glsl");
        static_assert(sizeof(BatchGpuData) == 24 && sizeof(VisibleItemGpuData) == 16 && sizeof(BatchDispatchGpuData) == 16 && sizeof(SlotMaskGpuData) == 16, "Triangle group data must match the structs in cull_data.glsl");

        const uint32_t viewCount = static_cast<uint32_t>(m_views.size());
        const uint32_t itemCount = scene.getItemCount();
        const uint32_t groupCount = scene.getItemGroupCount();

        m_culled = viewCount == 0 || itemCount == 0;

        if(m_culled)
            return true;

        m_space = makeSpace(scene);
        m_offsets = makeOffsets(scene, m_space, viewCount);

        const uint32_t reservedViews = m_memoryBudget > 0 ? std::max(viewCount, getMaxViews(scene)) : viewCount;

        if(!reserve(reservedViews * makeOffsets(scene, m_space, 1).end))
            return false;

        const std::span<const DrawBatch> batches = scene.getBatches();
        const gpu::FrameMemory viewMemory = commands.allocateFrameMemory(viewCount * sizeof(ViewGpuData), 16);
        const gpu::FrameMemory batchMemory = commands.allocateFrameMemory(batches.size() * sizeof(BatchGpuData), 16);
        const gpu::FrameMemory cullMemory = commands.allocateFrameMemory(sizeof(CullGpuData), 16);

        if(!viewMemory.valid() || !batchMemory.valid() || !cullMemory.valid())
            return false;

        auto* batchData = static_cast<BatchGpuData*>(batchMemory.data);

        for(size_t i = 0; i < batches.size(); ++i)
        {
            const BatchSpace& place = m_space.batches[i];
            batchData[i] = {batches[i].geometry->getGroupsAddress(), batches[i].firstItem, place.firstSlotGroup, place.slotLimit, place.firstCommand};
        }

        const uint64_t buffer = m_buffer->getDeviceAddress();

        CullGpuData data;
        data.views = viewMemory.deviceAddress;
        data.bounds = scene.getBoundsAddress();
        data.objects = scene.getObjectsAddress();
        data.items = scene.getItemsAddress();
        data.levels = scene.getLevelsAddress();
        data.instances = scene.getInstancesAddress();
        data.itemGroups = scene.getItemGroupsAddress();
        data.commands = buffer + m_offsets.commands;
        data.masks = buffer + m_offsets.masks;
        data.counts = buffer + m_offsets.counts;
        data.itemCount = itemCount;
        data.groupCount = groupCount;
        data.batchCount = static_cast<uint32_t>(batches.size());
        data.trackedObjectCount = scene.getTrackedObjectCount();
        data.previousObjects = scene.getPreviousObjectsAddress();
        data.batches = batchMemory.deviceAddress;
        data.itemLevels = buffer + m_offsets.itemLevels;
        data.slotsPerItemGroup = buffer + m_offsets.slotsPerItemGroup;
        data.visibleItems = buffer + m_offsets.visibleItems;
        data.dispatches = buffer + m_offsets.dispatches;
        data.slotMasks = buffer + m_offsets.slotMasks;
        data.commandsPerSlotGroup = buffer + m_offsets.commandsPerSlotGroup;
        data.commandsPerView = m_space.commandCount;
        data.slotGroupsPerView = m_space.slotGroupCount;
        data.splitsItems = m_unit == DrawUnit::TriangleGroups ? 1 : 0;

        std::memcpy(viewMemory.data, m_views.data(), viewMemory.size);
        std::memcpy(cullMemory.data, &data, sizeof(data));

        const PushConstants push{.cull = cullMemory.deviceAddress};

        startStep(commands, m_cullPipeline, push);
        commands.dispatch(groupCount, viewCount);

        startStep(commands, m_unit == DrawUnit::TriangleGroups ? m_visibleItemPipeline : m_commandPipeline, push);
        commands.dispatch(groupCount, viewCount);

        if(m_unit == DrawUnit::TriangleGroups)
        {
            runPerBatch(commands, m_trianglePipeline, push);
            runPerBatch(commands, m_triangleCommandPipeline, push);
        }

        commands.transition(*m_buffer, gpu::BufferState::Read);
        m_culled = true;
        return true;
    }

    void GpuDrawList::startStep(gpu::CommandList& commands, const gpu::ComputePipelineDesc& pipeline, PushConstants push) const
    {
        commands.transition(*m_buffer, gpu::BufferState::ComputeWrite);
        commands.bindPipeline(pipeline);
        commands.pushConstants(&push, sizeof(push));
    }

    void GpuDrawList::runPerBatch(gpu::CommandList& commands, const gpu::ComputePipelineDesc& pipeline, PushConstants push) const
    {
        commands.transition(*m_buffer, gpu::BufferState::Read);
        startStep(commands, pipeline, push);

        uint64_t dispatch = m_offsets.dispatches;

        for(push.view = 0; push.view < m_views.size(); ++push.view)
        {
            for(push.batch = 0; push.batch < m_space.batches.size(); ++push.batch)
            {
                commands.pushConstants(&push, sizeof(push));
                commands.dispatchIndirect(*m_buffer, dispatch);
                dispatch += sizeof(BatchDispatchGpuData);
            }
        }
    }

    bool GpuDrawList::record(gpu::CommandList& commands, const RenderScene& scene, uint32_t view, const math::Mat4& viewProjection, const MeshPipelines& pipelines, uint64_t sceneData) const
    {
        if(!m_culled)
            return false;

        MeshPushConstants push;
        push.viewProjection = viewProjection;
        push.objects = scene.getObjectsAddress();
        push.materials = scene.getMaterialsAddress();
        push.scene = sceneData;
        push.instances = scene.getInstancesAddress();

        const std::span<const DrawBatch> batches = scene.getBatches();
        const bool drawsAllSides = pipelines.opaque.cullMode == gpu::CullMode::None;

        for(size_t i = 0; i < batches.size(); ++i)
        {
            const DrawBatch& batch = batches[i];
            const DrawBatch* previous = i > 0 ? &batches[i - 1] : nullptr;
            const bool changesPipeline = !previous || previous->masked != batch.masked;

            if(changesPipeline)
            {
                commands.bindPipeline(batch.masked ? pipelines.masked : pipelines.opaque);
                commands.pushConstants(&push, sizeof(push));
            }

            if(changesPipeline || previous->doubleSided != batch.doubleSided)
                commands.setCullMode(drawsAllSides || batch.doubleSided ? gpu::CullMode::None : gpu::CullMode::Back);

            if(!previous || previous->mirrored != batch.mirrored)
                commands.setFrontFace(batch.mirrored ? gpu::FrontFace::Clockwise : gpu::FrontFace::CounterClockwise);

            if(!previous || previous->geometry != batch.geometry)
                batch.geometry->bind(commands);

            const uint64_t firstCommand = uint64_t(view) * m_space.commandCount + m_space.batches[i].firstCommand;
            const uint64_t count = view * batches.size() + i;

            commands.drawIndexedIndirectCount(*m_buffer, m_offsets.commands + firstCommand * sizeof(gpu::DrawIndexedCommand), *m_buffer, m_offsets.counts + count * sizeof(uint32_t), m_space.batches[i].commandCount);
        }

        return true;
    }

    bool GpuDrawList::reserve(uint64_t size)
    {
        if(size <= m_bufferSize)
            return true;

        const uint64_t roomy = size + size / 2;
        const uint64_t wanted = size <= m_memoryBudget ? std::min(roomy, m_memoryBudget) : roomy;

        m_buffer = gpu::Buffer::create(m_device, {gpu::BufferUsage::Storage, nullptr, wanted});
        m_bufferSize = m_buffer ? wanted : 0;
        return m_buffer != nullptr;
    }
} //namespace vlx::engine
