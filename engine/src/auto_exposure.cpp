#include "engine/auto_exposure.hpp"

#include "engine/camera.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/math.hpp"

#include "glm/gtc/packing.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace vlx::engine
{
    namespace
    {
        constexpr gpu::Format k_meterFormat = gpu::Format::RGBA16Sfloat;
        constexpr gpu::Extent2D k_meterExtent{64, 36};
        constexpr size_t k_meterPixels = size_t(k_meterExtent.width) * k_meterExtent.height;

        constexpr float k_middleGrey = 0.18f;
        constexpr float k_darkestShare = 0.1f;
        constexpr float k_brightestShare = 0.1f;

        struct MeterPush
        {
            uint32_t source;
            uint32_t padding;
            math::Vec2 targetTexel;
        };

        static_assert(offsetof(MeterPush, targetTexel) == 8 && sizeof(MeterPush) == 16, "MeterPush must match the shader push block");

        float exposureFor(float luminance)
        {
            return luminance - std::log2(1.2f * k_middleGrey);
        }

        float luminanceFor(float exposure)
        {
            return exposure + std::log2(1.2f * k_middleGrey);
        }
    } //namespace

    std::unique_ptr<AutoExposure> AutoExposure::create(gpu::Device& device)
    {
        gpu::GraphicsPipelineDesc pipeline;
        pipeline.vertexShader = gpu::loadShader("fullscreen.vert");
        pipeline.fragmentShader = gpu::loadShader("exposure_meter.frag");
        pipeline.colorFormat = k_meterFormat;
        pipeline.depthTest = false;
        pipeline.depthWrite = false;

        if(pipeline.vertexShader.empty() || pipeline.fragmentShader.empty())
            return nullptr;

        auto exposure = std::unique_ptr<AutoExposure>(new AutoExposure());
        exposure->m_pipeline = std::move(pipeline);

        for(Readback& readback : exposure->m_readbacks)
        {
            readback.buffer = gpu::Buffer::create(device, {gpu::BufferUsage::Readback, nullptr, k_meterPixels * sizeof(uint64_t)});

            if(!readback.buffer)
                return nullptr;
        }

        return exposure;
    }

    void AutoExposure::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_pipeline);
    }

    void AutoExposure::addPasses(graph::RenderGraph& graph, graph::TargetHandle color)
    {
        m_graph = &graph;
        m_color = color;
        m_meter = graph.createTarget({"Exposure meter", k_meterFormat, k_meterExtent});

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Auto exposure";
        pass->reads = {color};
        pass->execute = [this](gpu::CommandList& commands)
        {
            render(commands);
        };

        graph.addPass(std::move(pass));
    }

    void AutoExposure::setCamera(const Camera* camera)
    {
        m_camera = camera;
    }

    void AutoExposure::resetHistory()
    {
        for(Readback& readback : m_readbacks)
            readback.pending = false;

        m_luminance.reset();
        m_adapted = false;
    }

    void AutoExposure::setMeasuring(bool measuring)
    {
        m_measuring = measuring;
    }

    bool AutoExposure::isMeasuring() const
    {
        return m_measuring;
    }

    void AutoExposure::setSettings(const AutoExposureSettings& settings)
    {
        m_settings = settings;
    }

    const AutoExposureSettings& AutoExposure::getSettings() const
    {
        return m_settings;
    }

    float AutoExposure::adapt(float exposure, float seconds)
    {
        if(!m_settings.enabled || !m_luminance)
            return exposure;

        const float maximum = std::max(m_settings.minimum, m_settings.maximum);
        const float target = std::clamp(exposureFor(*m_luminance), m_settings.minimum, maximum) - m_settings.compensation;

        if(!m_adapted)
        {
            m_adapted = true;
            return target;
        }

        return target + (exposure - target) * std::exp(-m_settings.speed * seconds);
    }

    void AutoExposure::render(gpu::CommandList& commands)
    {
        Readback& readback = m_readbacks[m_frame++ % m_readbacks.size()];

        if(readback.pending)
            collect(readback);

        readback.pending = false;

        if(!m_settings.enabled)
        {
            m_luminance.reset();
            return;
        }

        if(!m_measuring || !m_camera || !measure(commands))
            return;

        commands.copyToBuffer(m_graph->getTexture(m_meter), *readback.buffer);
        readback.exposureScale = m_camera->getExposureScale();
        readback.pending = true;
    }

    bool AutoExposure::measure(gpu::CommandList& commands)
    {
        const gpu::TextureHandle meter = m_graph->getTexture(m_meter);

        if(!m_graph->getTexture(m_color).valid() || !meter.valid() || !commands.beginRendering(meter, gpu::ClearColor{}))
            return false;

        MeterPush push{};
        push.source = m_graph->getTextureIndex(m_color);
        push.targetTexel = math::Vec2(1.0f / static_cast<float>(k_meterExtent.width), 1.0f / static_cast<float>(k_meterExtent.height));

        commands.bindPipeline(m_pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
        commands.endRendering();

        return true;
    }

    void AutoExposure::collect(Readback& readback)
    {
        const void* mapped = readback.buffer->getMappedData();

        if(!mapped || readback.exposureScale <= 0.0f)
            return;

        std::array<uint64_t, k_meterPixels> pixels;
        std::memcpy(pixels.data(), mapped, sizeof(pixels));

        const float scale = std::log2(readback.exposureScale);
        const float darkest = luminanceFor(m_settings.minimum);

        m_samples.clear();
        float total = 0.0f;

        for(const uint64_t pixel : pixels)
        {
            const math::Vec4 value = glm::unpackHalf4x16(pixel);

            if(!std::isfinite(value.x) || !(value.y > 0.0f))
                continue;

            m_samples.push_back({std::max(value.x - scale, darkest), value.y});
            total += value.y;
        }

        if(m_samples.empty())
            return;

        std::sort(m_samples.begin(), m_samples.end(), [](const Sample& a, const Sample& b) { return a.luminance < b.luminance; });

        const float first = total * k_darkestShare;
        const float last = total * (1.0f - k_brightestShare);

        float position = 0.0f;
        float sum = 0.0f;
        float weight = 0.0f;

        for(const Sample& sample : m_samples)
        {
            const float used = std::min(position + sample.weight, last) - std::max(position, first);
            position += sample.weight;

            if(used <= 0.0f)
                continue;

            sum += sample.luminance * used;
            weight += used;
        }

        if(weight > 0.0f)
            m_luminance = sum / weight;
    }
} //namespace vlx::engine
