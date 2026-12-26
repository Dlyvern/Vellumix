#include "reflections.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <optional>
#include <utility>

namespace vlx::engine
{
    struct Reflections::GpuData
    {
        math::Mat4 previousFromCamera{1.0f};
        math::Mat4 cameraFromPrevious{1.0f};
        math::Vec3 cameraRight{1.0f, 0.0f, 0.0f};
        float thickness{0.0f};
        math::Vec3 cameraUp{0.0f, 1.0f, 0.0f};
        float thicknessShare{0.0f};
        math::Vec3 cameraForward{0.0f, 0.0f, -1.0f};
        float maxRoughness{0.0f};
        math::Vec3 sunDirection{0.0f, 1.0f, 0.0f};
        float farthest{0.0f};
        math::Vec2 projectionScale{1.0f};
        math::Vec2 projectionDepth{0.0f};
        math::Vec2 jitter{0.0f};
        int32_t width{0};
        int32_t height{0};
        int32_t rayOffsetX{0};
        int32_t rayOffsetY{0};
        int32_t rayStep{1};
        int32_t workStep{1};
        uint32_t frame{0};
        float historyScale{0.0f};
        uint32_t depthTexture{0};
        uint32_t colorTexture{0};
        uint32_t normalTexture{0};
        uint32_t mirrorTexture{0};
        uint32_t motionTexture{0};
        uint32_t hitTexture{0};
        uint32_t rayTexture{0};
        uint32_t reflectedTexture{0};
        uint32_t lengthTexture{0};
        uint32_t oldHistoryTexture{0};
        uint32_t oldSurfaceTexture{0};
        uint32_t newHistoryTexture{0};
        uint32_t newSurfaceTexture{0};
        uint32_t levels[k_levelCount]{};
    };

    std::unique_ptr<Reflections> Reflections::create(gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc depth;
        depth.vertexShader = gpu::loadSpirv(VLX_SHADER_DIR "/fullscreen.vert.spv");
        depth.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/reflection_depth.frag.spv");
        depth.colorFormat = gpu::Format::RG32Sfloat;
        depth.depthTest = false;
        depth.depthWrite = false;

        gpu::GraphicsPipelineDesc trace = depth;
        trace.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/reflection_trace.frag.spv");
        trace.colorFormat = gpu::Format::RGBA16Sfloat;
        trace.extraColorFormats = {gpu::Format::RGBA16Sfloat};

        gpu::GraphicsPipelineDesc resolve = trace;
        resolve.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/reflection_resolve.frag.spv");
        resolve.extraColorFormats = {gpu::Format::R16Sfloat};

        gpu::GraphicsPipelineDesc blend = trace;
        blend.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/reflection_blend.frag.spv");
        blend.extraColorFormats = {gpu::Format::RG16Sfloat};

        gpu::GraphicsPipelineDesc blur = trace;
        blur.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/reflection_blur.frag.spv");
        blur.extraColorFormats.clear();

        gpu::GraphicsPipelineDesc view = depth;
        view.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/reflection_view.frag.spv");
        view.colorFormat = colorFormat;

        gpu::GraphicsPipelineDesc apply = view;
        apply.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/reflection_apply.frag.spv");
        apply.blendMode = gpu::BlendMode::Premultiplied;

        for(const gpu::GraphicsPipelineDesc* pipeline : {&depth, &trace, &resolve, &blend, &blur, &apply, &view})
        {
            if(pipeline->vertexShader.empty() || pipeline->fragmentShader.empty())
                return nullptr;
        }

        auto reflections = std::unique_ptr<Reflections>(new Reflections());
        reflections->m_depthPipeline = std::move(depth);
        reflections->m_tracePipeline = std::move(trace);
        reflections->m_resolvePipeline = std::move(resolve);
        reflections->m_blendPipeline = std::move(blend);
        reflections->m_blurPipeline = std::move(blur);
        reflections->m_applyPipeline = std::move(apply);
        reflections->m_viewPipeline = std::move(view);
        return reflections;
    }

    std::vector<gpu::Format> Reflections::getSurfaceFormats()
    {
        return {gpu::Format::RG16Sfloat, gpu::Format::RGBA8Unorm, gpu::Format::RG11B10Ufloat};
    }

    void Reflections::createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth)
    {
        const std::vector<gpu::Format> formats = getSurfaceFormats();

        m_graph = &graph;
        m_color = color;
        m_depth = depth;
        m_normal = graph.createTarget({"Surface normal", formats[0], {1, 1}});
        m_mirror = graph.createTarget({"Surface mirror", formats[1], {1, 1}});
        m_softReflection = graph.createTarget({"Soft reflection", formats[2], {1, 1}});

        for(graph::TargetHandle& level : m_levels)
            level = graph.createTarget({"Reflection depth", m_depthPipeline.colorFormat, {1, 1}});

        m_hit = graph.createTarget({"Reflection hit", m_tracePipeline.colorFormat, {1, 1}});
        m_ray = graph.createTarget({"Reflection ray", m_tracePipeline.extraColorFormats[0], {1, 1}});
        m_reflected = graph.createTarget({"Reflected color", m_resolvePipeline.colorFormat, {1, 1}});
        m_length = graph.createTarget({"Reflection length", m_resolvePipeline.extraColorFormats[0], {1, 1}});

        for(graph::TargetHandle& history : m_history)
            history = graph.createTarget({"Reflection history", m_blendPipeline.colorFormat, {1, 1}});

        for(graph::TargetHandle& surface : m_historySurface)
            surface = graph.createTarget({"Reflection history surface", m_blendPipeline.extraColorFormats[0], {1, 1}});
    }

    void Reflections::setMotion(graph::TargetHandle motion)
    {
        m_motion = motion;
    }

    std::vector<graph::TargetHandle> Reflections::getReadTargets() const
    {
        return {m_color, m_depth, m_motion, m_normal, m_mirror, m_softReflection};
    }

    std::vector<graph::TargetHandle> Reflections::getSurfaceTargets() const
    {
        return {m_normal, m_mirror, m_softReflection};
    }

    std::vector<graph::TargetHandle> Reflections::getRayTargets() const
    {
        return {m_hit, m_ray};
    }

    std::vector<graph::TargetHandle> Reflections::getWorkTargets() const
    {
        return {m_reflected, m_length, m_history[0], m_history[1], m_historySurface[0], m_historySurface[1]};
    }

    uint32_t Reflections::getRayStep() const
    {
        return m_settings.quality == ReflectionQuality::High ? 1 : 2;
    }

    uint32_t Reflections::getWorkStep() const
    {
        return m_settings.quality == ReflectionQuality::Low ? 2 : 1;
    }

    gpu::Extent2D Reflections::shrink(gpu::Extent2D extent, uint32_t step)
    {
        return {(extent.width + step - 1) / step, (extent.height + step - 1) / step};
    }

    void Reflections::resize(std::span<const graph::TargetHandle> targets, gpu::Extent2D extent) const
    {
        for(const graph::TargetHandle target : targets)
            m_graph->resizeTarget(target, extent);
    }

    bool Reflections::prepareTargets()
    {
        const gpu::Extent2D full = m_graph->getExtent(m_color);
        const gpu::Extent2D work = shrink(full, getWorkStep());
        const gpu::Extent2D old = m_graph->getExtent(m_history[0]);
        const std::vector<graph::TargetHandle> surface = getSurfaceTargets();

        if(old.width != work.width || old.height != work.height)
            resetHistory();

        resize(surface, full);
        resize(getRayTargets(), shrink(full, getRayStep()));
        resize(getWorkTargets(), work);

        gpu::Extent2D extent = full;

        for(const graph::TargetHandle level : m_levels)
        {
            extent = shrink(extent, 2);
            m_graph->resizeTarget(level, extent);
        }

        return std::ranges::all_of(surface, [this](graph::TargetHandle target) { return m_graph->getTexture(target).valid(); });
    }

    void Reflections::releaseTargets()
    {
        constexpr gpu::Extent2D k_unused{1, 1};

        resize(getSurfaceTargets(), k_unused);
        resize(getRayTargets(), k_unused);
        resize(getWorkTargets(), k_unused);
        resize(m_levels, k_unused);
        resetHistory();
    }

    void Reflections::resetHistory()
    {
        m_historyExposure = 0.0f;
    }

    void Reflections::setSettings(const ReflectionSettings& settings)
    {
        m_settings = settings;
    }

    const ReflectionSettings& Reflections::getSettings() const
    {
        return m_settings;
    }

    void Reflections::addSurfaceAttachments(std::vector<gpu::ColorAttachment>& colors) const
    {
        for(const graph::TargetHandle target : getSurfaceTargets())
            colors.push_back({m_graph->getTexture(target), gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f}});
    }

    uint64_t Reflections::render(gpu::CommandList& commands, const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection)
    {
        const uint64_t data = writeData(commands, camera, jitter, sunDirection);

        ++m_frame;
        m_historyExposure = 0.0f;

        if(data == 0 || !traceRays(commands, data) || !smoothRays(commands, data))
            return 0;

        m_previousViewProjection = camera.getProjectionMatrix() * camera.getViewMatrix();
        m_previousCameraToWorld = getCameraToWorld(camera);
        m_historyExposure = camera.getExposureScale();
        m_historyIndex ^= 1u;

        return data;
    }

    bool Reflections::traceRays(gpu::CommandList& commands, uint64_t data) const
    {
        struct DepthPush
        {
            uint64_t data{0};
            uint32_t level{0};
        };

        DepthPush push{data, 0};

        for(const graph::TargetHandle level : m_levels)
        {
            ++push.level;

            if(!draw(commands, {&level, 1}, m_depthPipeline, &push, sizeof(push)))
                return false;
        }

        return draw(commands, getRayTargets(), m_tracePipeline, &data, sizeof(data));
    }

    bool Reflections::smoothRays(gpu::CommandList& commands, uint64_t data) const
    {
        const graph::TargetHandle resolved[]{m_reflected, m_length};
        const graph::TargetHandle blended[]{m_history[m_historyIndex], m_historySurface[m_historyIndex]};

        return draw(commands, resolved, m_resolvePipeline, &data, sizeof(data))
            && draw(commands, blended, m_blendPipeline, &data, sizeof(data))
            && draw(commands, {&m_reflected, 1}, m_blurPipeline, &data, sizeof(data));
    }

    void Reflections::apply(gpu::CommandList& commands, uint64_t data, uint64_t skyData, uint64_t probeData) const
    {
        struct ApplyPush
        {
            uint64_t reflection{0};
            uint64_t sky{0};
            uint64_t probes{0};
            uint32_t softReflectionTexture{0};
            uint32_t hasSky{0};
            uint32_t hasProbes{0};
        };

        static_assert(offsetof(ApplyPush, softReflectionTexture) == 24 && offsetof(ApplyPush, hasProbes) == 32, "ApplyPush must match the shader push block");

        ApplyPush push;
        push.reflection = data;
        push.sky = skyData;
        push.probes = probeData;
        push.softReflectionTexture = m_graph->getTextureIndex(m_softReflection);
        push.hasSky = skyData != 0 ? 1 : 0;
        push.hasProbes = probeData != 0 ? 1 : 0;

        draw(commands, {&m_color, 1}, m_applyPipeline, &push, sizeof(push));
    }

    void Reflections::renderView(gpu::CommandList& commands, uint64_t data, bool raysOnly) const
    {
        struct ViewPush
        {
            uint64_t reflection{0};
            uint32_t softReflectionTexture{0};
            uint32_t raysOnly{0};
        };

        const ViewPush push{data, m_graph->getTextureIndex(m_softReflection), raysOnly ? 1u : 0u};
        draw(commands, {&m_color, 1}, m_viewPipeline, &push, sizeof(push));
    }

    uint64_t Reflections::writeData(gpu::CommandList& commands, const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection) const
    {
        static_assert(offsetof(GpuData, cameraRight) == 128 && offsetof(GpuData, sunDirection) == 176 && offsetof(GpuData, projectionScale) == 192 && offsetof(GpuData, width) == 216 && offsetof(GpuData, rayStep) == 232 && offsetof(GpuData, depthTexture) == 248 && offsetof(GpuData, levels) == 300 && sizeof(GpuData) == 324, "GpuData must match the shader ReflectionData block");

        struct RayOffset
        {
            int32_t x;
            int32_t y;
        };

        constexpr float k_thickness = 0.03f;
        constexpr float k_thicknessShare = 0.01f;
        constexpr std::array<RayOffset, 4> k_rayOffsets{{{0, 0}, {1, 1}, {1, 0}, {0, 1}}};

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(GpuData), 16);

        if(!memory.valid())
            return 0;

        const math::Mat4 projection = camera.getProjectionMatrix();
        const math::Mat4 cameraToWorld = getCameraToWorld(camera);
        const gpu::Extent2D full = m_graph->getExtent(m_color);
        const RayOffset rayOffset = getRayStep() > getWorkStep() ? k_rayOffsets[m_frame % k_rayOffsets.size()] : RayOffset{0, 0};

        GpuData data;
        data.previousFromCamera = m_previousViewProjection * cameraToWorld;
        data.cameraFromPrevious = math::inverse(cameraToWorld) * m_previousCameraToWorld;
        data.cameraRight = camera.getRight();
        data.thickness = k_thickness;
        data.cameraUp = camera.getUp();
        data.thicknessShare = k_thicknessShare;
        data.cameraForward = camera.getForward();
        data.maxRoughness = m_settings.roughnessLimit;
        data.sunDirection = sunDirection;
        data.farthest = camera.getFar();
        data.projectionScale = {projection[0][0], projection[1][1]};
        data.projectionDepth = {projection[2][2], projection[3][2]};
        data.jitter = jitter;
        data.width = static_cast<int32_t>(full.width);
        data.height = static_cast<int32_t>(full.height);
        data.rayOffsetX = rayOffset.x;
        data.rayOffsetY = rayOffset.y;
        data.rayStep = static_cast<int32_t>(getRayStep());
        data.workStep = static_cast<int32_t>(getWorkStep());
        data.frame = m_frame;
        data.historyScale = m_historyExposure > 0.0f ? camera.getExposureScale() / m_historyExposure : 0.0f;
        data.depthTexture = m_graph->getTextureIndex(m_depth);
        data.colorTexture = m_graph->getTextureIndex(m_color);
        data.normalTexture = m_graph->getTextureIndex(m_normal);
        data.mirrorTexture = m_graph->getTextureIndex(m_mirror);
        data.motionTexture = m_graph->getTextureIndex(m_motion);
        data.hitTexture = m_graph->getTextureIndex(m_hit);
        data.rayTexture = m_graph->getTextureIndex(m_ray);
        data.reflectedTexture = m_graph->getTextureIndex(m_reflected);
        data.lengthTexture = m_graph->getTextureIndex(m_length);
        data.oldHistoryTexture = m_graph->getTextureIndex(m_history[m_historyIndex ^ 1u]);
        data.oldSurfaceTexture = m_graph->getTextureIndex(m_historySurface[m_historyIndex ^ 1u]);
        data.newHistoryTexture = m_graph->getTextureIndex(m_history[m_historyIndex]);
        data.newSurfaceTexture = m_graph->getTextureIndex(m_historySurface[m_historyIndex]);

        for(uint32_t level = 0; level < k_levelCount; ++level)
            data.levels[level] = m_graph->getTextureIndex(m_levels[level]);

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    math::Mat4 Reflections::getCameraToWorld(const Camera& camera)
    {
        return {math::Vec4(camera.getRight(), 0.0f), math::Vec4(camera.getUp(), 0.0f), math::Vec4(camera.getForward(), 0.0f), math::Vec4(camera.getPosition(), 1.0f)};
    }

    bool Reflections::draw(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const
    {
        std::vector<gpu::ColorAttachment> colors;

        for(const graph::TargetHandle target : targets)
        {
            colors.push_back({m_graph->getTexture(target), std::nullopt});

            if(!colors.back().texture.valid())
                return false;
        }

        if(!commands.beginRendering(colors))
            return false;

        commands.bindPipeline(pipeline);
        commands.pushConstants(push, pushSize);
        commands.draw(3);
        commands.endRendering();

        for(const gpu::ColorAttachment& color : colors)
            commands.transition(color.texture, gpu::TextureState::Sampled);

        return true;
    }
} //namespace vlx::engine
