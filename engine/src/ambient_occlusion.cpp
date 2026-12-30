#include "ambient_occlusion.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/math.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <utility>

namespace vlx::engine
{
    struct AmbientOcclusion::GpuData
    {
        math::Vec3 cameraRight{1.0f, 0.0f, 0.0f};
        float radius{0.0f};
        math::Vec3 cameraUp{0.0f, 1.0f, 0.0f};
        float strength{0.0f};
        math::Vec3 cameraForward{0.0f, 0.0f, -1.0f};
        float farthest{0.0f};
        math::Vec2 projectionScale{1.0f};
        math::Vec2 projectionDepth{0.0f};
        int32_t width{0};
        int32_t height{0};
        uint32_t sliceCount{0};
        uint32_t stepCount{0};
        uint32_t depthTexture{0};
        uint32_t rawTexture{0};
        uint32_t levels[k_levelCount]{};
    };

    struct AmbientOcclusion::PushConstants
    {
        uint64_t data{0};
        uint32_t level{0};
    };

    std::unique_ptr<AmbientOcclusion> AmbientOcclusion::create()
    {
        gpu::GraphicsPipelineDesc depth;
        depth.vertexShader = gpu::loadShader("fullscreen.vert");
        depth.fragmentShader = gpu::loadShader("ambient_occlusion_depth.frag");
        depth.colorFormat = gpu::Format::R32Sfloat;
        depth.depthTest = false;
        depth.depthWrite = false;

        gpu::GraphicsPipelineDesc occlusion = depth;
        occlusion.fragmentShader = gpu::loadShader("ambient_occlusion.frag");
        occlusion.colorFormat = gpu::Format::RGBA8Unorm;

        gpu::GraphicsPipelineDesc blur = occlusion;
        blur.fragmentShader = gpu::loadShader("ambient_occlusion_blur.frag");

        if(depth.vertexShader.empty() || depth.fragmentShader.empty() || occlusion.fragmentShader.empty() || blur.fragmentShader.empty())
            return nullptr;

        auto ambientOcclusion = std::unique_ptr<AmbientOcclusion>(new AmbientOcclusion());
        ambientOcclusion->m_depthPipeline = std::move(depth);
        ambientOcclusion->m_occlusionPipeline = std::move(occlusion);
        ambientOcclusion->m_blurPipeline = std::move(blur);
        return ambientOcclusion;
    }

    void AmbientOcclusion::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::GraphicsPipelineDesc* pipeline : {&m_depthPipeline, &m_occlusionPipeline, &m_blurPipeline})
            device.preparePipeline(*pipeline);
    }

    void AmbientOcclusion::createTargets(graph::RenderGraph& graph, graph::TargetHandle depth)
    {
        m_graph = &graph;
        m_depth = depth;

        for(graph::TargetHandle& level : m_levels)
            level = graph.createTarget({"Ambient occlusion depth", m_depthPipeline.colorFormat, {1, 1}});

        m_raw = graph.createTarget({"Ambient occlusion raw", m_occlusionPipeline.colorFormat, {1, 1}});
        m_result = graph.createTarget({"Ambient occlusion", m_blurPipeline.colorFormat, {1, 1}});
    }

    graph::TargetHandle AmbientOcclusion::getResult() const
    {
        return m_result;
    }

    void AmbientOcclusion::setSettings(const AmbientOcclusionSettings& settings)
    {
        m_settings = settings;
        m_settings.strength = std::clamp(settings.strength, 0.0f, AmbientOcclusionSettings::k_maxStrength);
        m_settings.radius = std::clamp(settings.radius, AmbientOcclusionSettings::k_minRadius, AmbientOcclusionSettings::k_maxRadius);
    }

    const AmbientOcclusionSettings& AmbientOcclusion::getSettings() const
    {
        return m_settings;
    }

    bool AmbientOcclusion::render(gpu::CommandList& commands, const Camera& camera)
    {
        const gpu::Extent2D full = m_graph->getExtent(m_depth);

        if(full.width == 0 || full.height == 0)
            return false;

        resizeTargets(full);

        PushConstants push;
        push.data = writeData(commands, camera, full);

        if(push.data == 0)
            return false;

        for(uint32_t level = 0; level < k_levelCount; ++level)
        {
            push.level = level;

            if(!draw(commands, m_levels[level], m_depthPipeline, push))
                return false;
        }

        return draw(commands, m_raw, m_occlusionPipeline, push) && draw(commands, m_result, m_blurPipeline, push);
    }

    void AmbientOcclusion::releaseTargets()
    {
        resizeTargets({1, 1});
    }

    void AmbientOcclusion::resizeTargets(gpu::Extent2D full)
    {
        gpu::Extent2D extent = full;

        for(const graph::TargetHandle level : m_levels)
        {
            m_graph->resizeTarget(level, extent);
            extent = {(extent.width + 1) / 2, (extent.height + 1) / 2};
        }

        m_graph->resizeTarget(m_raw, full);
        m_graph->resizeTarget(m_result, full);
    }

    uint64_t AmbientOcclusion::writeData(gpu::CommandList& commands, const Camera& camera, gpu::Extent2D full) const
    {
        static_assert(offsetof(GpuData, projectionScale) == 48 && offsetof(GpuData, width) == 64 && offsetof(GpuData, depthTexture) == 80 && offsetof(GpuData, levels) == 88 && sizeof(GpuData) == 108, "GpuData must match the shader OcclusionData block");

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(GpuData), 16);

        if(!memory.valid())
            return 0;

        const math::Mat4 projection = camera.getProjectionMatrix();

        GpuData data;
        data.cameraRight = camera.getRight();
        data.radius = m_settings.radius;
        data.cameraUp = camera.getUp();
        data.strength = m_settings.strength;
        data.cameraForward = camera.getForward();
        data.farthest = camera.getFar() * k_farthestShare;
        data.projectionScale = {projection[0][0], projection[1][1]};
        data.projectionDepth = {projection[2][2], projection[3][2]};
        data.width = static_cast<int32_t>(full.width);
        data.height = static_cast<int32_t>(full.height);
        data.depthTexture = m_graph->getTextureIndex(m_depth);
        data.rawTexture = m_graph->getTextureIndex(m_raw);

        for(uint32_t level = 0; level < k_levelCount; ++level)
            data.levels[level] = m_graph->getTextureIndex(m_levels[level]);

        switch(m_settings.quality)
        {
            case AmbientOcclusionQuality::Low:
                data.sliceCount = 2;
                data.stepCount = 4;
                break;
            case AmbientOcclusionQuality::Medium:
                data.sliceCount = 3;
                data.stepCount = 6;
                break;
            case AmbientOcclusionQuality::High:
                data.sliceCount = 4;
                data.stepCount = 8;
                break;
        }

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    bool AmbientOcclusion::draw(gpu::CommandList& commands, graph::TargetHandle target, const gpu::GraphicsPipelineDesc& pipeline, const PushConstants& push) const
    {
        const gpu::TextureHandle texture = m_graph->getTexture(target);

        if(!texture.valid() || !commands.beginRendering(texture, gpu::ClearColor{}))
            return false;

        commands.bindPipeline(pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
        commands.endRendering();
        commands.transition(texture, gpu::TextureState::Sampled);

        return true;
    }
} //namespace vlx::engine
