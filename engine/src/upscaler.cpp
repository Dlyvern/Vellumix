#include "engine/upscaler.hpp"

#include "engine/camera.hpp"
#include "jitter.hpp"
#include "screen_motion.hpp"

#include "vellumix/gpu/dlss.hpp"
#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <string>
#include <utility>

namespace vlx::engine
{
    struct Upscaler::GpuData
    {
        int32_t renderWidth{0};
        int32_t renderHeight{0};
        int32_t upscaleWidth{0};
        int32_t upscaleHeight{0};
        math::Vec2 projectionDepth{0.0f};
        math::Vec2 jitter{0.0f};
        math::Vec2 previousJitter{0.0f};
        float jitterCount{0.0f};
        float exposureChange{1.0f};
        float frameIndex{0.0f};
        float sharpening{0.0f};
        uint32_t colorTexture{0};
        uint32_t depthTexture{0};
        uint32_t motionTexture{0};
        uint32_t dilatedMotionTexture{0};
        uint32_t dilatedDepthTexture{0};
        uint32_t reconstructedDepthTexture{0};
        uint32_t intermediateTexture{0};
        uint32_t lumaTexture{0};
        uint32_t previousLumaTexture{0};
        uint32_t lumaHistoryTexture{0};
        uint32_t previousLumaHistoryTexture{0};
        uint32_t accumulationTexture{0};
        uint32_t previousAccumulationTexture{0};
        uint32_t reactiveMasksTexture{0};
        uint32_t shadingChangeTexture{0};
        uint32_t farthestDepthTexture{0};
        uint32_t changeTextures[k_changeLevels]{};
        uint32_t newLocksTexture{0};
        uint32_t historyTexture{0};
        uint32_t previousHistoryTexture{0};
        uint32_t outputTexture{0};
        uint32_t doubtTexture{0};
    };

    Upscaler::Upscaler(gpu::Device& device) : m_device(device) {}

    Upscaler::~Upscaler() = default;

    std::unique_ptr<Upscaler> Upscaler::create(gpu::Device& device)
    {
        constexpr std::array<const char*, k_stepCount> k_shaders
        {
            "fsr3_prepare_inputs.comp",
            "fsr3_farthest_depth.comp",
            "fsr3_shading_change_pyramid.comp",
            "fsr3_shading_change.comp",
            "fsr3_prepare_reactivity.comp",
            "fsr3_luma_instability.comp",
            "fsr3_accumulate.comp",
            "fsr3_sharpen.comp"
        };

        auto upscaler = std::unique_ptr<Upscaler>(new Upscaler(device));

        for(uint32_t step = 0; step < k_stepCount; ++step)
        {
            upscaler->m_pipelines[step].shader = gpu::loadShader(k_shaders[step]);

            if(upscaler->m_pipelines[step].shader.empty())
                return nullptr;
        }

        return upscaler;
    }

    void Upscaler::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::ComputePipelineDesc& pipeline : m_pipelines)
            device.preparePipeline(pipeline);
    }

    bool Upscaler::isReady(gpu::Device& device) const
    {
        return std::ranges::all_of(m_pipelines, [&device](const gpu::ComputePipelineDesc& pipeline) { return device.isPipelineReady(pipeline); });
    }

    void Upscaler::addPasses(graph::RenderGraph& graph, graph::TargetHandle color, const ScreenMotion& screenMotion, graph::TargetHandle viewport)
    {
        m_graph = &graph;
        m_color = color;
        m_screenMotion = &screenMotion;
        m_viewport = viewport;
        m_targets.clear();

        const auto createTarget = [this, &graph](std::string name, gpu::Format format)
        {
            graph::TargetDesc desc;
            desc.name = std::move(name);
            desc.format = format;
            desc.extent = {1, 1};
            desc.storage = true;

            m_targets.push_back(graph.createTarget(desc));
            return m_targets.back();
        };

        m_dilatedMotion = createTarget("Upscaler motion", gpu::Format::RG16Sfloat);
        m_dilatedDepth = createTarget("Upscaler depth", gpu::Format::R32Sfloat);
        m_reconstructedDepth = createTarget("Upscaler previous depth", gpu::Format::R32Uint);
        m_intermediate = createTarget("Upscaler intermediate", gpu::Format::R16Sfloat);
        m_reactiveMasks = createTarget("Upscaler masks", gpu::Format::RGBA8Unorm);
        m_farthestDepth = createTarget("Upscaler farthest depth", gpu::Format::R16Sfloat);
        m_shadingChange = createTarget("Upscaler shading change", gpu::Format::R8Unorm);
        m_newLocks = createTarget("Upscaler locks", gpu::Format::R8Unorm);
        m_output = createTarget("Upscaled color", gpu::Format::RGBA16Sfloat);

        for(graph::TargetHandle& target : m_changeLevels)
            target = createTarget("Upscaler change level", gpu::Format::RG16Sfloat);

        for(graph::TargetHandle& target : m_luma)
            target = createTarget("Upscaler luma", gpu::Format::R16Sfloat);

        for(graph::TargetHandle& target : m_lumaHistory)
            target = createTarget("Upscaler luma history", gpu::Format::RGBA16Sfloat);

        for(graph::TargetHandle& target : m_accumulation)
            target = createTarget("Upscaler accumulation", gpu::Format::R8Unorm);

        for(graph::TargetHandle& target : m_history)
            target = createTarget("Upscaler history", gpu::Format::RGBA16Sfloat);

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Upscaling";
        pass->reads = screenMotion.getReadTargets();
        pass->reads.push_back(color);
        pass->execute = [this](gpu::CommandList& commands) { render(commands); };
        graph.addPass(std::move(pass));
    }

    void Upscaler::setCamera(const Camera* camera)
    {
        m_camera = camera;
    }

    void Upscaler::resetHistory()
    {
        m_previousExposure = 0.0f;
    }

    void Upscaler::setMode(Upscaling mode)
    {
        m_mode = mode;
    }

    Upscaling Upscaler::getMode() const
    {
        const bool possible = m_camera && m_camera->getProjectionMode() == Camera::ProjectionMode::Perspective;
        return possible ? m_mode : Upscaling::Off;
    }

    void Upscaler::setMethod(UpscalingMethod method)
    {
        m_method = method;

        if(m_dlss && method != UpscalingMethod::Dlss)
            m_dlss->release();
    }

    UpscalingMethod Upscaler::getMethod() const
    {
        return m_method;
    }

    void Upscaler::setSharpness(float sharpness)
    {
        m_sharpness = std::clamp(sharpness, 0.0f, 1.0f);
    }

    float Upscaler::getSharpness() const
    {
        return m_sharpness;
    }

    void Upscaler::setPictureScale(float scale)
    {
        m_pictureScale = std::clamp(scale, 0.25f, 1.0f);
    }

    float Upscaler::getPictureScale() const
    {
        return m_pictureScale;
    }

    gpu::Extent2D Upscaler::getPictureExtent(gpu::Extent2D viewport) const
    {
        return divide(viewport, 1.0f / m_pictureScale);
    }

    gpu::Extent2D Upscaler::getRenderExtent(gpu::Extent2D viewport) const
    {
        return divide(getPictureExtent(viewport), getRatio());
    }

    gpu::Extent2D Upscaler::divide(gpu::Extent2D extent, float ratio)
    {
        if(extent.width == 0 || extent.height == 0)
            return extent;

        return
        {
            std::max(static_cast<uint32_t>(static_cast<float>(extent.width) / ratio), 1u),
            std::max(static_cast<uint32_t>(static_cast<float>(extent.height) / ratio), 1u)
        };
    }

    graph::TargetHandle Upscaler::getResult() const
    {
        return getMode() == Upscaling::Off ? m_color : m_output;
    }

    math::Vec2 Upscaler::getJitter() const
    {
        return getMode() == Upscaling::Off ? math::Vec2(0.0f) : getPixelShift(m_jitterFrame, getJitterCount());
    }

    float Upscaler::getTextureBias() const
    {
        return getMode() == Upscaling::Off ? 0.0f : -std::log2(getRatio()) - 1.0f;
    }

    void Upscaler::render(gpu::CommandList& commands)
    {
        const gpu::Extent2D full = getPictureExtent(m_graph->getExtent(m_viewport));
        const gpu::Extent2D size = m_graph->getExtent(m_color);

        if(getMode() == Upscaling::Off || full.width == 0 || full.height == 0 || size.width == 0 || size.height == 0)
        {
            resizeTargets({1, 1}, {1, 1});
            m_previousExposure = 0.0f;

            if(m_dlss)
                m_dlss->release();

            return;
        }

        if(m_method == UpscalingMethod::Dlss && renderDlss(commands, size, full))
            return;

        renderFsr(commands, size, full);
    }

    bool Upscaler::renderDlss(gpu::CommandList& commands, gpu::Extent2D size, gpu::Extent2D full)
    {
        if(!m_dlss)
            m_dlss = gpu::Dlss::create(m_device);

        if(!m_dlss)
        {
            m_method = UpscalingMethod::Fsr;
            return false;
        }

        gpu::DlssDesc desc{size, full, gpu::DlssQuality::Quality};

        if(getMode() == Upscaling::Balanced)
            desc.quality = gpu::DlssQuality::Balanced;
        else if(getMode() == Upscaling::Performance)
            desc.quality = gpu::DlssQuality::Performance;

        if(!m_dlss->prepare(commands, desc))
            return false;

        resizeDlssTargets(full);

        if(!hasAllTargets())
            return true;

        m_current = 0;

        const float exposure = m_camera->getExposureScale();
        const uint64_t data = uploadData(commands, exposure);

        if(data == 0)
            return true;

        const math::Vec2 jitter = getJitter();

        gpu::DlssFrame frame;
        frame.color = m_graph->getTexture(m_color);
        frame.depth = m_graph->getTexture(m_screenMotion->getDepth());
        frame.motion = m_graph->getTexture(m_screenMotion->getMotion());
        frame.output = m_graph->getTexture(m_sharpness > 0.0f ? m_history[0] : m_output);
        frame.jitterX = jitter.x;
        frame.jitterY = jitter.y;
        frame.motionScaleX = -static_cast<float>(size.width);
        frame.motionScaleY = -static_cast<float>(size.height);
        frame.preExposure = exposure;
        frame.reset = m_previousExposure <= 0.0f;

        if(!m_dlss->render(commands, frame))
            return false;

        if(m_sharpness > 0.0f)
            dispatch(commands, Step::Sharpen, data, full, 16, {m_output});

        m_previousExposure = exposure;
        ++m_jitterFrame;
        return true;
    }

    void Upscaler::renderFsr(gpu::CommandList& commands, gpu::Extent2D size, gpu::Extent2D full)
    {
        if(resizeTargets(size, full))
            m_previousExposure = 0.0f;

        if(!hasAllTargets())
            return;

        if(m_previousExposure <= 0.0f)
        {
            for(uint32_t i = 0; i < 2; ++i)
            {
                clear(commands, m_luma[i], 0.0f);
                clear(commands, m_lumaHistory[i], 0.0f);
                clear(commands, m_accumulation[i], 0.0f);
                clear(commands, m_history[i], 0.0f);
            }

            clear(commands, m_newLocks, 0.0f);

            m_previousJitter = getJitter();
            m_framesSinceReset = 0;
        }

        clear(commands, m_reconstructedDepth, 1.0f);

        const float exposure = m_camera->getExposureScale();
        const uint64_t data = uploadData(commands, exposure);

        if(data == 0)
            return;

        const gpu::Extent2D half{std::max(size.width / 2, 1u), std::max(size.height / 2, 1u)};

        dispatch(commands, Step::PrepareInputs, data, size, 8, {m_dilatedMotion, m_dilatedDepth, m_reconstructedDepth, m_intermediate, m_luma[m_current]});
        dispatch(commands, Step::FarthestDepth, data, size, 64, {m_farthestDepth});
        dispatch(commands, Step::ShadingChangePyramid, data, size, 64, {m_changeLevels[0], m_changeLevels[1], m_changeLevels[2]});
        dispatch(commands, Step::ShadingChange, data, half, 8, {m_shadingChange});
        dispatch(commands, Step::PrepareReactivity, data, size, 8, {m_reactiveMasks, m_newLocks, m_accumulation[m_current]});
        dispatch(commands, Step::LumaInstability, data, size, 8, {m_lumaHistory[m_current], m_intermediate});
        dispatch(commands, Step::Accumulate, data, full, 8, {m_history[m_current], m_newLocks, m_output});

        if(m_sharpness > 0.0f)
            dispatch(commands, Step::Sharpen, data, full, 16, {m_output});

        m_previousJitter = getJitter();
        m_previousExposure = exposure;
        m_current ^= 1u;
        ++m_jitterFrame;
        ++m_framesSinceReset;
    }

    bool Upscaler::resizeTargets(gpu::Extent2D size, gpu::Extent2D full)
    {
        const gpu::Extent2D oldSize = m_graph->getExtent(m_dilatedDepth);
        const gpu::Extent2D oldFull = m_graph->getExtent(m_output);

        if(oldSize.width == size.width && oldSize.height == size.height && oldFull.width == full.width && oldFull.height == full.height)
            return false;

        const auto shrink = [size](uint32_t level) -> gpu::Extent2D
        {
            return {std::max(size.width >> level, 1u), std::max(size.height >> level, 1u)};
        };

        for(const graph::TargetHandle target : {m_dilatedMotion, m_dilatedDepth, m_reconstructedDepth, m_intermediate, m_reactiveMasks, m_luma[0], m_luma[1], m_lumaHistory[0], m_lumaHistory[1], m_accumulation[0], m_accumulation[1]})
            m_graph->resizeTarget(target, size);

        for(const graph::TargetHandle target : {m_farthestDepth, m_shadingChange})
            m_graph->resizeTarget(target, shrink(1));

        for(uint32_t level = 0; level < k_changeLevels; ++level)
            m_graph->resizeTarget(m_changeLevels[level], shrink(level + 1));

        for(const graph::TargetHandle target : {m_history[0], m_history[1], m_newLocks, m_output})
            m_graph->resizeTarget(target, full);

        return true;
    }

    void Upscaler::resizeDlssTargets(gpu::Extent2D full)
    {
        for(const graph::TargetHandle target : m_targets)
        {
            const bool used = target == m_output || (target == m_history[0] && m_sharpness > 0.0f);
            m_graph->resizeTarget(target, used ? full : gpu::Extent2D{1, 1});
        }
    }

    bool Upscaler::hasAllTargets() const
    {
        return std::ranges::all_of(m_targets, [this](graph::TargetHandle target) { return m_graph->getTexture(target).valid(); });
    }

    void Upscaler::clear(gpu::CommandList& commands, graph::TargetHandle target, float value) const
    {
        const gpu::TextureHandle texture = m_graph->getTexture(target);

        if(!commands.beginRendering(texture, gpu::ClearColor{value, value, value, value}))
            return;

        commands.endRendering();
        commands.transition(texture, gpu::TextureState::Sampled);
    }

    uint64_t Upscaler::uploadData(gpu::CommandList& commands, float exposure) const
    {
        static_assert(offsetof(GpuData, projectionDepth) == 16 && offsetof(GpuData, jitterCount) == 40 && offsetof(GpuData, colorTexture) == 56 && offsetof(GpuData, changeTextures) == 120 && offsetof(GpuData, doubtTexture) == 148 && sizeof(GpuData) == 152, "GpuData must match the shader UpscalerData block");

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(GpuData), 16);

        if(!memory.valid())
            return 0;

        const gpu::Extent2D size = m_graph->getExtent(m_color);
        const gpu::Extent2D full = getPictureExtent(m_graph->getExtent(m_viewport));
        const math::Mat4 projection = m_camera->getProjectionMatrix();
        const uint32_t previous = m_current ^ 1u;

        GpuData data;
        data.renderWidth = static_cast<int32_t>(size.width);
        data.renderHeight = static_cast<int32_t>(size.height);
        data.upscaleWidth = static_cast<int32_t>(full.width);
        data.upscaleHeight = static_cast<int32_t>(full.height);
        data.projectionDepth = {projection[2][2], projection[3][2]};
        data.jitter = getJitter();
        data.previousJitter = m_previousJitter;
        data.jitterCount = static_cast<float>(getJitterCount());
        data.exposureChange = m_previousExposure > 0.0f ? exposure / m_previousExposure : 1.0f;
        data.frameIndex = static_cast<float>(m_framesSinceReset);
        data.sharpening = m_sharpness > 0.0f ? std::exp2(2.0f * m_sharpness - 2.0f) : 0.0f;
        data.colorTexture = m_graph->getTextureIndex(m_color);
        data.depthTexture = m_graph->getTextureIndex(m_screenMotion->getDepth());
        data.motionTexture = m_graph->getTextureIndex(m_screenMotion->getMotion());
        data.dilatedMotionTexture = m_graph->getTextureIndex(m_dilatedMotion);
        data.dilatedDepthTexture = m_graph->getTextureIndex(m_dilatedDepth);
        data.reconstructedDepthTexture = m_graph->getTextureIndex(m_reconstructedDepth);
        data.intermediateTexture = m_graph->getTextureIndex(m_intermediate);
        data.lumaTexture = m_graph->getTextureIndex(m_luma[m_current]);
        data.previousLumaTexture = m_graph->getTextureIndex(m_luma[previous]);
        data.lumaHistoryTexture = m_graph->getTextureIndex(m_lumaHistory[m_current]);
        data.previousLumaHistoryTexture = m_graph->getTextureIndex(m_lumaHistory[previous]);
        data.accumulationTexture = m_graph->getTextureIndex(m_accumulation[m_current]);
        data.previousAccumulationTexture = m_graph->getTextureIndex(m_accumulation[previous]);
        data.reactiveMasksTexture = m_graph->getTextureIndex(m_reactiveMasks);
        data.shadingChangeTexture = m_graph->getTextureIndex(m_shadingChange);
        data.farthestDepthTexture = m_graph->getTextureIndex(m_farthestDepth);
        data.newLocksTexture = m_graph->getTextureIndex(m_newLocks);
        data.historyTexture = m_graph->getTextureIndex(m_history[m_current]);
        data.previousHistoryTexture = m_graph->getTextureIndex(m_history[previous]);
        data.outputTexture = m_graph->getTextureIndex(m_output);
        data.doubtTexture = m_screenMotion->getDoubtIndex();

        for(uint32_t level = 0; level < k_changeLevels; ++level)
            data.changeTextures[level] = m_graph->getTextureIndex(m_changeLevels[level]);

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    void Upscaler::dispatch(gpu::CommandList& commands, Step step, uint64_t data, gpu::Extent2D size, uint32_t groupSize, std::initializer_list<graph::TargetHandle> writes) const
    {
        for(const graph::TargetHandle target : writes)
            commands.transition(m_graph->getTexture(target), gpu::TextureState::ComputeWrite);

        commands.bindPipeline(m_pipelines[static_cast<size_t>(step)]);
        commands.pushConstants(&data, sizeof(data));
        commands.dispatch((size.width + groupSize - 1) / groupSize, (size.height + groupSize - 1) / groupSize);

        for(const graph::TargetHandle target : writes)
            commands.transition(m_graph->getTexture(target), gpu::TextureState::Sampled);
    }

    float Upscaler::getRatio() const
    {
        switch(getMode())
        {
            case Upscaling::Off: return 1.0f;
            case Upscaling::Quality: return 1.5f;
            case Upscaling::Balanced: return 1.7f;
            case Upscaling::Performance: return 2.0f;
        }

        return 1.0f;
    }

    uint32_t Upscaler::getJitterCount() const
    {
        return static_cast<uint32_t>(8.0f * getRatio() * getRatio());
    }
} //namespace vlx::engine
