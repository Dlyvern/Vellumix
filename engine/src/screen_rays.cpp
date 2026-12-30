#include "screen_rays.hpp"

#include "scene_surface.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <cstddef>
#include <cstring>
#include <optional>
#include <string>
#include <utility>

namespace vlx::engine
{
    gpu::GraphicsPipelineDesc ScreenRays::makePipeline(const char* fragmentShader, gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc pipeline;
        pipeline.vertexShader = gpu::loadShader("fullscreen.vert");
        pipeline.fragmentShader = gpu::loadShader(std::string(fragmentShader) + ".frag");
        pipeline.colorFormat = colorFormat;
        pipeline.depthTest = false;
        pipeline.depthWrite = false;
        return pipeline;
    }

    std::unique_ptr<ScreenRays> ScreenRays::create()
    {
        gpu::GraphicsPipelineDesc depth = makePipeline("reflection_depth", gpu::Format::RG32Sfloat);

        if(depth.vertexShader.empty() || depth.fragmentShader.empty())
            return nullptr;

        auto rays = std::unique_ptr<ScreenRays>(new ScreenRays());
        rays->m_depthPipeline = std::move(depth);
        return rays;
    }

    void ScreenRays::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_depthPipeline);
    }

    void ScreenRays::createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth, const SceneSurface& surface)
    {
        m_graph = &graph;
        m_surface = &surface;
        m_color = color;
        m_depth = depth;

        for(graph::TargetHandle& level : m_levels)
            level = graph.createTarget({"Ray depth", m_depthPipeline.colorFormat, {1, 1}});
    }

    void ScreenRays::setMotion(graph::TargetHandle motion)
    {
        m_motion = motion;
    }

    std::vector<graph::TargetHandle> ScreenRays::getReadTargets() const
    {
        std::vector<graph::TargetHandle> targets = m_surface->getReadTargets();
        targets.insert(targets.end(), {m_color, m_depth, m_motion});
        return targets;
    }

    void ScreenRays::prepareTargets()
    {
        gpu::Extent2D extent = getExtent();

        for(const graph::TargetHandle level : m_levels)
        {
            extent = shrink(extent, 2);
            m_graph->resizeTarget(level, extent);
        }
    }

    void ScreenRays::releaseTargets()
    {
        resize(m_levels, {1, 1});
    }

    gpu::Extent2D ScreenRays::getExtent() const
    {
        return m_graph->getExtent(m_color);
    }

    ScreenRays::Data ScreenRays::makeCameraData(const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection) const
    {
        constexpr float k_thickness = 0.03f;
        constexpr float k_thicknessShare = 0.01f;

        const math::Mat4 projection = camera.getProjectionMatrix();
        const gpu::Extent2D extent = getExtent();

        Data data;
        data.cameraRight = camera.getRight();
        data.thickness = k_thickness;
        data.cameraUp = camera.getUp();
        data.thicknessShare = k_thicknessShare;
        data.cameraForward = camera.getForward();
        data.sunDirection = sunDirection;
        data.farthest = camera.getFar();
        data.projectionScale = {projection[0][0], projection[1][1]};
        data.projectionDepth = {projection[2][2], projection[3][2]};
        data.jitter = jitter;
        data.width = static_cast<int32_t>(extent.width);
        data.height = static_cast<int32_t>(extent.height);
        data.depthTexture = m_graph->getTextureIndex(m_depth);
        data.normalTexture = m_surface->getNormalTexture();
        data.mirrorTexture = m_surface->getMirrorTexture();
        data.diffuseTexture = m_surface->getDiffuseTexture();
        return data;
    }

    bool ScreenRays::begin(gpu::CommandList& commands, const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection)
    {
        const math::Mat4 cameraToWorld = getCameraToWorld(camera);
        const float exposure = camera.getExposureScale();
        const uint32_t frame = m_data.frame + 1;

        m_data = makeCameraData(camera, jitter, sunDirection);
        m_data.previousFromCamera = m_viewProjection * cameraToWorld;
        m_data.cameraFromPrevious = math::inverse(cameraToWorld) * m_cameraToWorld;
        m_data.frame = frame;
        m_data.colorTexture = m_graph->getTextureIndex(m_color);
        m_data.motionTexture = m_graph->getTextureIndex(m_motion);

        for(uint32_t level = 0; level < k_levelCount; ++level)
            m_data.levels[level] = m_graph->getTextureIndex(m_levels[level]);

        m_exposureChange = m_exposure > 0.0f ? exposure / m_exposure : 0.0f;
        m_exposure = exposure;
        m_viewProjection = camera.getProjectionMatrix() * camera.getViewMatrix();
        m_cameraToWorld = cameraToWorld;

        struct DepthPush
        {
            uint64_t data{0};
            uint32_t level{0};
        };

        DepthPush push{write(commands, m_data), 0};

        if(push.data == 0)
            return false;

        for(const graph::TargetHandle level : m_levels)
        {
            ++push.level;

            if(!draw(commands, {&level, 1}, m_depthPipeline, &push, sizeof(push)))
                return false;
        }

        return true;
    }

    ScreenRays::Data ScreenRays::makeData(uint32_t rayStep, uint32_t workStep, bool hasHistory) const
    {
        struct RayOffset
        {
            int32_t x;
            int32_t y;
        };

        constexpr std::array<RayOffset, 4> k_rayOffsets{{{0, 0}, {1, 1}, {1, 0}, {0, 1}}};
        const RayOffset rayOffset = rayStep > workStep ? k_rayOffsets[m_data.frame % k_rayOffsets.size()] : RayOffset{0, 0};

        Data data = m_data;
        data.rayStep = static_cast<int32_t>(rayStep);
        data.workStep = static_cast<int32_t>(workStep);
        data.rayOffsetX = rayOffset.x * data.workStep;
        data.rayOffsetY = rayOffset.y * data.workStep;
        data.historyScale = hasHistory ? m_exposureChange : 0.0f;
        return data;
    }

    uint64_t ScreenRays::write(gpu::CommandList& commands, const Data& data)
    {
        static_assert(offsetof(Data, cameraRight) == 128 && offsetof(Data, sunDirection) == 176 && offsetof(Data, projectionScale) == 192 && offsetof(Data, width) == 216 && offsetof(Data, rayStep) == 232 && offsetof(Data, depthTexture) == 248 && offsetof(Data, mirrorTexture) == 264 && offsetof(Data, hitTexture) == 276 && offsetof(Data, levels) == 308 && sizeof(Data) == 332, "ScreenRays::Data must match the shader ScreenRayData block");

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(Data), 16);

        if(!memory.valid())
            return 0;

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    gpu::Extent2D ScreenRays::shrink(gpu::Extent2D extent, uint32_t step)
    {
        return {(extent.width + step - 1) / step, (extent.height + step - 1) / step};
    }

    void ScreenRays::resize(std::span<const graph::TargetHandle> targets, gpu::Extent2D extent) const
    {
        for(const graph::TargetHandle target : targets)
            m_graph->resizeTarget(target, extent);
    }

    bool ScreenRays::draw(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const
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

    void ScreenRays::drawOnColor(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const
    {
        static_cast<void>(draw(commands, {&m_color, 1}, pipeline, push, pushSize));
    }

    math::Mat4 ScreenRays::getCameraToWorld(const Camera& camera)
    {
        return {math::Vec4(camera.getRight(), 0.0f), math::Vec4(camera.getUp(), 0.0f), math::Vec4(camera.getForward(), 0.0f), math::Vec4(camera.getPosition(), 1.0f)};
    }
} //namespace vlx::engine
