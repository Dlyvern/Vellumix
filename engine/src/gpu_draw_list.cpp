#include "gpu_draw_list.hpp"

#include "vellumix/gpu/shader_file.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstring>

namespace vlx::engine
{
    std::unique_ptr<GpuDrawList> GpuDrawList::create(gpu::Device& device, uint64_t memoryBudget)
    {
        auto list = std::unique_ptr<GpuDrawList>(new GpuDrawList(device, memoryBudget));
        list->m_cullPipeline.shader = gpu::loadSpirv(VLX_SHADER_DIR "/cull.comp.spv");
        list->m_commandPipeline.shader = gpu::loadSpirv(VLX_SHADER_DIR "/draw_commands.comp.spv");

        if(list->m_cullPipeline.shader.empty() || list->m_commandPipeline.shader.empty())
            return nullptr;

        return list;
    }

    GpuDrawList::GpuDrawList(gpu::Device& device, uint64_t memoryBudget) : m_device(device), m_memoryBudget(memoryBudget)
    {

    }

    uint64_t GpuDrawList::getViewBytes(const RenderScene& scene)
    {
        return scene.getItemCount() * sizeof(gpu::DrawIndexedCommand) + scene.getItemGroupCount() * sizeof(uint64_t) + scene.getBatches().size() * sizeof(uint32_t);
    }

    uint32_t GpuDrawList::getMaxViews(const RenderScene& scene) const
    {
        const uint64_t fitting = m_memoryBudget / std::max<uint64_t>(getViewBytes(scene), 1);
        return static_cast<uint32_t>(std::clamp<uint64_t>(fitting, k_minViews, k_maxViews));
    }

    void GpuDrawList::clear()
    {
        m_views.clear();
        m_culled = false;
    }

    uint32_t GpuDrawList::addView(const math::Frustum& frustum, const DetailLimit& detail, DrawFilter filter, uint64_t counter)
    {
        return addView(std::span(&frustum, 1), detail, filter, counter);
    }

    uint32_t GpuDrawList::addView(std::span<const math::Frustum> frustums, const DetailLimit& detail, DrawFilter filter, uint64_t counter)
    {
        ViewGpuData& view = m_views.emplace_back();
        view.counter = counter;
        view.filter = filter;
        view.detail = detail;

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

    bool GpuDrawList::cull(gpu::CommandList& commands, const RenderScene& scene)
    {
        static_assert(offsetof(ViewGpuData, counter) == 192 && offsetof(ViewGpuData, detail) == 208 && sizeof(DetailLimit) == 20 && sizeof(ViewGpuData) == 240, "ViewGpuData must match the View struct in cull_data.glsl");
        static_assert(offsetof(CullGpuData, counts) == 72 && offsetof(CullGpuData, batchCount) == 88 && offsetof(CullGpuData, previousObjects) == 96, "CullGpuData must match the Cull block in cull_data.glsl");

        const uint32_t viewCount = static_cast<uint32_t>(m_views.size());
        const uint32_t itemCount = scene.getItemCount();
        const uint32_t groupCount = scene.getItemGroupCount();

        m_culled = viewCount == 0 || itemCount == 0;

        if(m_culled)
            return true;

        if(!reserve(std::max(viewCount, getMaxViews(scene)) * getViewBytes(scene)))
            return false;

        const gpu::FrameMemory viewMemory = commands.allocateFrameMemory(viewCount * sizeof(ViewGpuData), 16);
        const gpu::FrameMemory cullMemory = commands.allocateFrameMemory(sizeof(CullGpuData), 16);

        if(!viewMemory.valid() || !cullMemory.valid())
            return false;

        const uint64_t masksOffset = uint64_t(viewCount) * itemCount * sizeof(gpu::DrawIndexedCommand);
        m_countsOffset = masksOffset + uint64_t(viewCount) * groupCount * sizeof(uint64_t);

        CullGpuData data;
        data.views = viewMemory.deviceAddress;
        data.bounds = scene.getBoundsAddress();
        data.objects = scene.getObjectsAddress();
        data.items = scene.getItemsAddress();
        data.levels = scene.getLevelsAddress();
        data.instances = scene.getInstancesAddress();
        data.itemGroups = scene.getItemGroupsAddress();
        data.commands = m_buffer->getDeviceAddress();
        data.masks = data.commands + masksOffset;
        data.counts = data.commands + m_countsOffset;
        data.itemCount = itemCount;
        data.groupCount = groupCount;
        data.batchCount = static_cast<uint32_t>(scene.getBatches().size());
        data.trackedObjectCount = scene.getTrackedObjectCount();
        data.previousObjects = scene.getPreviousObjectsAddress();

        std::memcpy(viewMemory.data, m_views.data(), viewMemory.size);
        std::memcpy(cullMemory.data, &data, sizeof(data));

        for(const gpu::ComputePipelineDesc* pipeline : {&m_cullPipeline, &m_commandPipeline})
        {
            commands.transition(*m_buffer, gpu::BufferState::ComputeWrite);
            commands.bindPipeline(*pipeline);
            commands.pushConstants(&cullMemory.deviceAddress, sizeof(cullMemory.deviceAddress));
            commands.dispatch(groupCount, viewCount);
        }

        commands.transition(*m_buffer, gpu::BufferState::Read);
        m_culled = true;
        return true;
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

        for(size_t i = 0; i < batches.size(); ++i)
        {
            const DrawBatch& batch = batches[i];
            const DrawBatch* previous = i > 0 ? &batches[i - 1] : nullptr;

            if(!previous || previous->masked != batch.masked)
            {
                commands.bindPipeline(batch.masked ? pipelines.masked : pipelines.opaque);
                commands.pushConstants(&push, sizeof(push));
            }

            if(!previous || previous->mirrored != batch.mirrored)
                commands.setFrontFace(batch.mirrored ? gpu::FrontFace::Clockwise : gpu::FrontFace::CounterClockwise);

            if(!previous || previous->geometry != batch.geometry)
                batch.geometry->bind(commands);

            const uint64_t firstCommand = uint64_t(view) * scene.getItemCount() + batch.firstItem;
            const uint64_t count = view * batches.size() + i;

            commands.drawIndexedIndirectCount(*m_buffer, firstCommand * sizeof(gpu::DrawIndexedCommand), *m_buffer, m_countsOffset + count * sizeof(uint32_t), batch.itemCount);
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
