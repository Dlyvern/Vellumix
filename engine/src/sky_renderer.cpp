#include "engine/sky_renderer.hpp"

#include "engine/components/light.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

namespace vlx::engine
{
    namespace
    {
        constexpr double k_groundRadius = 6360.0;
        constexpr double k_atmosphereHeight = 100.0;
        constexpr double k_rayleighScattering[3]{5.802e-3, 13.558e-3, 33.1e-3};
        constexpr double k_rayleighScaleHeight = 8.0;
        constexpr double k_mieExtinction = 4.44e-3;
        constexpr double k_mieScaleHeight = 1.2;
        constexpr double k_ozoneAbsorption[3]{0.65e-3, 1.881e-3, 0.085e-3};
        constexpr double k_ozoneCenter = 25.0;
        constexpr double k_ozoneHalfWidth = 15.0;
        constexpr int k_transmittanceSteps = 96;

        constexpr float k_tableScale = 1024.0f;
        constexpr float k_minAltitude = 0.002f;
        constexpr float k_maxAltitude = 60.0f;
        constexpr float k_cloudThickness = 1.3f;
        constexpr float k_cirrusSpeed = 2.5f;
        constexpr float k_iblInterval = 0.1f;
        constexpr float k_iblCameraStep = 25.0f;
        constexpr float k_historyWeight = 0.92f;
        constexpr float k_changedHistoryWeight = 0.5f;

        constexpr gpu::Extent2D k_transmittanceExtent{256, 64};
        constexpr gpu::Extent2D k_multiScatteringExtent{32, 32};
        constexpr gpu::Extent2D k_skyViewExtent{256, 128};
        constexpr gpu::Extent2D k_noiseExtent{528, 528};
        constexpr gpu::Extent2D k_iblExtent{196, 130};
        constexpr uint32_t k_environmentSize = 128;
        constexpr uint32_t k_cloudShadowResolution = 128;
        constexpr float k_cloudShadowSize = 8192.0f;

        constexpr gpu::ClearColor k_clear{0.0f, 0.0f, 0.0f, 1.0f};

        struct SkyGpuData
        {
            math::Mat4 inverseViewProjection{1.0f};
            math::Mat4 previousViewProjection{1.0f};
            math::Vec3 cameraPosition{0.0f};
            float cameraAltitude{0.0f};
            math::Vec3 sunDirection{0.0f, 1.0f, 0.0f};
            float sunAngularRadius{0.0f};
            math::Vec3 luminanceScale{0.0f};
            float haze{1.0f};
            math::Vec3 groundColor{0.0f};
            float sunDiskScale{0.0f};
            math::Vec2 cloudOffset{0.0f};
            math::Vec2 cirrusOffset{0.0f};
            math::Vec2 cloudExtent{1.0f};
            float cloudBottom{0.0f};
            float cloudTop{0.0f};
            float cloudCoverage{0.0f};
            float cloudDensity{0.0f};
            float cirrusAmount{0.0f};
            float time{0.0f};
            float historyWeight{0.0f};
            float aerialPerspective{0.0f};
            uint32_t frameIndex{0};
            uint32_t cloudSteps{0};
            uint32_t transmittanceTexture{SkyLighting::k_noTexture};
            uint32_t multiScatteringTexture{SkyLighting::k_noTexture};
            uint32_t skyViewTexture{SkyLighting::k_noTexture};
            uint32_t ambientTexture{SkyLighting::k_noTexture};
            uint32_t noiseTexture{SkyLighting::k_noTexture};
            uint32_t cloudTexture{SkyLighting::k_noTexture};
            uint32_t cloudHistoryTexture{SkyLighting::k_noTexture};
            uint32_t depthTexture{SkyLighting::k_noTexture};
        };

        static_assert(offsetof(SkyGpuData, cameraPosition) == 128 && offsetof(SkyGpuData, cloudOffset) == 192 && offsetof(SkyGpuData, cloudCoverage) == 224 && offsetof(SkyGpuData, transmittanceTexture) == 256 && sizeof(SkyGpuData) == 288, "SkyGpuData must match the shader SkyData block");

        struct TablePush
        {
            uint64_t sky;
        };

        struct CompositePush
        {
            uint64_t sky;
            math::Vec2 extent;
            uint64_t probes;
            uint32_t hasProbes;
        };

        struct DownsamplePush
        {
            uint32_t source;
            float size;
        };

        struct IblPush
        {
            uint32_t environment[SkyRenderer::k_environmentLevels];
        };

        struct CloudShadowPush
        {
            uint64_t sky;
            math::Vec2 origin;
            float size;
            float resolution;
        };

        static_assert(offsetof(CompositePush, extent) == 8 && offsetof(CompositePush, probes) == 16 && offsetof(CompositePush, hasProbes) == 24, "CompositePush must match the shader push block");
        static_assert(offsetof(CloudShadowPush, origin) == 8 && offsetof(CloudShadowPush, size) == 16 && sizeof(CloudShadowPush) == 24, "CloudShadowPush must match the shader push block");

        double smoothStep(double low, double high, double value)
        {
            const double t = std::clamp((value - low) / (high - low), 0.0, 1.0);
            return t * t * (3.0 - 2.0 * t);
        }

        math::Vec3 computeSunTransmittance(float cameraAltitude, float sunHeight, float haze, float angularRadius)
        {
            const double altitude = cameraAltitude;
            const double mu = sunHeight;
            const double r = k_groundRadius + altitude;
            const double horizon = -std::sqrt(altitude * (2.0 * k_groundRadius + altitude)) / r;
            const double visible = smoothStep(-angularRadius, angularRadius, mu - horizon);

            if(visible <= 0.0)
                return math::Vec3(0.0f);

            const double shell = k_groundRadius + k_atmosphereHeight;
            const double range = -r * mu + std::sqrt(std::max(r * r * mu * mu + (shell - r) * (shell + r), 0.0));

            double opticalDepth[3]{0.0, 0.0, 0.0};
            double t = 0.0;

            for(int i = 0; i < k_transmittanceSteps; ++i)
            {
                const double fraction = static_cast<double>(i + 1) / k_transmittanceSteps;
                const double next = range * fraction * fraction;
                const double dt = next - t;
                const double middle = t + dt * 0.5;
                const double height = std::max(std::sqrt(r * r + middle * middle + 2.0 * r * middle * mu) - k_groundRadius, 0.0);

                const double rayleigh = std::exp(-height / k_rayleighScaleHeight);
                const double mie = std::exp(-height / k_mieScaleHeight) * haze;
                const double ozone = std::max(0.0, 1.0 - std::abs(height - k_ozoneCenter) / k_ozoneHalfWidth);

                for(int channel = 0; channel < 3; ++channel)
                    opticalDepth[channel] += (k_rayleighScattering[channel] * rayleigh + k_mieExtinction * mie + k_ozoneAbsorption[channel] * ozone) * dt;

                t = next;
            }

            return math::Vec3(static_cast<float>(std::exp(-opticalDepth[0]) * visible), static_cast<float>(std::exp(-opticalDepth[1]) * visible), static_cast<float>(std::exp(-opticalDepth[2]) * visible));
        }

        components::Sky sanitize(const components::Sky& sky)
        {
            components::Sky result = sky;
            result.haze = std::clamp(sky.haze, 0.0f, 20.0f);
            result.groundColor = math::min(math::max(sky.groundColor, math::Vec3(0.0f)), math::Vec3(1.0f));
            result.sunDiskSize = std::clamp(sky.sunDiskSize, 0.05f, 20.0f);
            result.cloudCoverage = std::clamp(sky.cloudCoverage, 0.0f, 1.0f);
            result.cloudDensity = std::clamp(sky.cloudDensity, 0.0f, 4.0f);
            result.cloudAltitude = std::clamp(sky.cloudAltitude, 200.0f, 6000.0f);
            result.highClouds = std::clamp(sky.highClouds, 0.0f, 1.0f);
            result.windSpeed = std::clamp(sky.windSpeed, 0.0f, 200.0f);

            return result;
        }

        uint32_t cloudSteps(CloudQuality quality)
        {
            switch(quality)
            {
                case CloudQuality::Low: return 32;
                case CloudQuality::Medium: return 56;
                case CloudQuality::High: return 96;
            }

            return 56;
        }

        bool differs(const math::Vec3& a, const math::Vec3& b, float tolerance)
        {
            return std::abs(a.x - b.x) > tolerance || std::abs(a.y - b.y) > tolerance || std::abs(a.z - b.z) > tolerance;
        }
    } //namespace

    std::unique_ptr<SkyRenderer> SkyRenderer::create(gpu::Format colorFormat)
    {
        const gpu::Shader vertexShader = gpu::loadShader("fullscreen.vert");

        if(vertexShader.empty())
            return nullptr;

        bool loaded = true;

        const auto makePipeline = [&](const char* fragmentShader, gpu::Format format)
        {
            gpu::GraphicsPipelineDesc pipeline;
            pipeline.vertexShader = vertexShader;
            pipeline.fragmentShader = gpu::loadShader(fragmentShader);
            pipeline.colorFormat = format;
            pipeline.depthTest = false;
            pipeline.depthWrite = false;

            loaded = loaded && !pipeline.fragmentShader.empty();
            return pipeline;
        };

        auto renderer = std::unique_ptr<SkyRenderer>(new SkyRenderer());
        renderer->m_transmittancePipeline = makePipeline("sky_transmittance.frag", gpu::Format::RGBA16Sfloat);
        renderer->m_multiScatteringPipeline = makePipeline("sky_multiscatter.frag", gpu::Format::RGBA16Sfloat);
        renderer->m_skyViewPipeline = makePipeline("sky_view.frag", gpu::Format::RGBA16Sfloat);
        renderer->m_ambientPipeline = makePipeline("sky_ambient.frag", gpu::Format::RGBA16Sfloat);
        renderer->m_noisePipeline = makePipeline("sky_noise.frag", gpu::Format::RGBA8Unorm);
        renderer->m_environmentPipeline = makePipeline("sky_environment.frag", gpu::Format::RGBA16Sfloat);
        renderer->m_downsamplePipeline = makePipeline("sky_downsample.frag", gpu::Format::RGBA16Sfloat);
        renderer->m_iblPipeline = makePipeline("sky_ibl.frag", gpu::Format::RGBA16Sfloat);
        renderer->m_cloudPipeline = makePipeline("sky_clouds.frag", gpu::Format::RGBA16Sfloat);
        renderer->m_cloudShadowPipeline = makePipeline("sky_cloud_shadow.frag", gpu::Format::R8Unorm);
        renderer->m_compositePipeline = makePipeline("sky_composite.frag", colorFormat);
        renderer->m_compositePipeline.blendMode = gpu::BlendMode::Premultiplied;
        renderer->m_compositeHazePipeline = makePipeline("sky_composite_haze.frag", colorFormat);
        renderer->m_compositeHazePipeline.extraColorFormats = {gpu::Format::R16Sfloat};
        renderer->m_compositeHazePipeline.blendMode = gpu::BlendMode::Premultiplied;

        if(!loaded)
            return nullptr;

        return renderer;
    }

    void SkyRenderer::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::GraphicsPipelineDesc* pipeline : {&m_transmittancePipeline, &m_multiScatteringPipeline, &m_skyViewPipeline, &m_ambientPipeline, &m_noisePipeline, &m_environmentPipeline, &m_downsamplePipeline, &m_iblPipeline, &m_cloudPipeline, &m_cloudShadowPipeline, &m_compositePipeline, &m_compositeHazePipeline})
            device.preparePipeline(*pipeline);
    }

    void SkyRenderer::addLightingPasses(graph::RenderGraph& graph)
    {
        m_graph = &graph;

        m_transmittance = graph.createTarget({"Sky transmittance", gpu::Format::RGBA16Sfloat, k_transmittanceExtent});
        m_multiScattering = graph.createTarget({"Sky multiple scattering", gpu::Format::RGBA16Sfloat, k_multiScatteringExtent});
        m_skyView = graph.createTarget({"Sky view", gpu::Format::RGBA16Sfloat, k_skyViewExtent});
        m_ambient = graph.createTarget({"Sky ambient", gpu::Format::RGBA16Sfloat, {1, 1}});
        m_noise = graph.createTarget({"Cloud noise", gpu::Format::RGBA8Unorm, k_noiseExtent});
        m_ibl = graph.createTarget({"Sky IBL", gpu::Format::RGBA16Sfloat, k_iblExtent});
        m_cloudShadow = graph.createTarget({"Cloud shadow", gpu::Format::R8Unorm, {k_cloudShadowResolution, k_cloudShadowResolution}});

        for(uint32_t level = 0; level < k_environmentLevels; ++level)
        {
            const uint32_t size = (k_environmentSize >> level) + 2;
            m_environment[level] = graph.createTarget({"Sky environment", gpu::Format::RGBA16Sfloat, {size, size}});
        }

        for(graph::TargetHandle& target : m_clouds)
            target = graph.createTarget({"Clouds", gpu::Format::RGBA16Sfloat, {1, 1}});

        m_cloudExtent = {1, 1};

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Sky lighting";
        pass->execute = [this](gpu::CommandList& commands)
        {
            updateLighting(commands);
        };

        graph.addPass(std::move(pass));
    }

    void SkyRenderer::addSkyPasses(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth)
    {
        m_color = color;
        m_depth = depth;
        m_hazeOpacity = graph.createTarget({"Haze opacity", m_compositeHazePipeline.extraColorFormats[0], {1, 1}});

        auto cloudPass = std::make_unique<graph::RenderGraphPass>();
        cloudPass->name = "Clouds";
        cloudPass->reads = {depth};
        cloudPass->execute = [this](gpu::CommandList& commands)
        {
            drawClouds(commands);
        };

        graph.addPass(std::move(cloudPass));

        auto skyPass = std::make_unique<graph::RenderGraphPass>();
        skyPass->name = "Sky";
        skyPass->reads = {depth};
        skyPass->execute = [this](gpu::CommandList& commands)
        {
            drawSky(commands);
        };

        graph.addPass(std::move(skyPass));
    }

    void SkyRenderer::setScene(Scene* scene)
    {
        m_scene = scene;
    }

    void SkyRenderer::setCamera(const Camera* camera)
    {
        m_camera = camera;
    }

    void SkyRenderer::resetHistory()
    {
        m_cloudHistory = false;
    }

    void SkyRenderer::advance(float seconds)
    {
        const float angle = math::radians(m_windDirection);
        const math::Vec2 wind = math::Vec2(std::cos(angle), std::sin(angle)) * (m_windSpeed * seconds * 0.001f);

        m_time += seconds;
        m_frameSeconds = seconds;
        m_cloudOffset -= wind;
        m_cirrusOffset -= wind * k_cirrusSpeed;
    }

    void SkyRenderer::setVisible(bool visible)
    {
        m_visible = visible;
    }

    bool SkyRenderer::isVisible() const
    {
        return m_visible;
    }

    void SkyRenderer::setSettings(const SkySettings& settings)
    {
        m_settings = settings;
    }

    const SkySettings& SkyRenderer::getSettings() const
    {
        return m_settings;
    }

    const SkyLighting& SkyRenderer::getLighting() const
    {
        return m_lighting;
    }

    void SkyRenderer::setProbeData(uint64_t address)
    {
        m_probeData = address;
    }

    void SkyRenderer::setHazeSaving(bool enabled)
    {
        m_savesHaze = enabled;
    }

    uint32_t SkyRenderer::getHazeTexture() const
    {
        return m_hazeSaved ? m_graph->getTextureIndex(m_hazeOpacity) : SkyLighting::k_noTexture;
    }

    uint64_t SkyRenderer::getHazeData() const
    {
        return m_hazeDrawn ? m_skyData : 0;
    }

    const components::Sky* SkyRenderer::findSky(Scene& scene)
    {
        const components::Sky* found = nullptr;
        uint32_t count = 0;

        scene.each<components::Sky>([&](Entity, const components::Sky& sky)
        {
            if(count++ == 0)
                found = &sky;
        });

        if(count > 1 && !m_warnedExtraSkies)
        {
            VLX_WARN("Scene has {} skies, only the first one is used", count);
            m_warnedExtraSkies = true;
        }

        return found;
    }

    SkyRenderer::Sun SkyRenderer::findSun(Scene& scene) const
    {
        Sun sun;
        bool found = false;

        scene.each<components::DirectionalLight>([&](Entity entity, const components::DirectionalLight& light)
        {
            if(found)
                return;

            found = true;
            sun.direction = math::normalize(entity.getWorldRotation() * math::Vec3(0.0f, 0.0f, 1.0f));
            sun.illuminance = light.color * light.illuminance;
        });

        return sun;
    }

    void SkyRenderer::resizeClouds()
    {
        const gpu::Extent2D full = m_graph->getExtent(m_color);
        const gpu::Extent2D extent{std::max((full.width + 1) / 2, 1u), std::max((full.height + 1) / 2, 1u)};

        if(extent.width == m_cloudExtent.width && extent.height == m_cloudExtent.height)
            return;

        for(const graph::TargetHandle target : m_clouds)
            m_graph->resizeTarget(target, extent);

        m_cloudExtent = extent;
        m_cloudHistory = false;
    }

    bool SkyRenderer::drawTable(gpu::CommandList& commands, graph::TargetHandle target, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize)
    {
        const gpu::TextureHandle texture = m_graph->getTexture(target);

        if(!texture.valid() || !commands.beginRendering(texture, k_clear))
            return false;

        commands.bindPipeline(pipeline);
        commands.pushConstants(push, pushSize);
        commands.draw(3);
        commands.endRendering();
        commands.transition(texture, gpu::TextureState::Sampled);

        return true;
    }

    void SkyRenderer::drawEnvironment(gpu::CommandList& commands)
    {
        gpu::GpuZone zone(commands, "Sky IBL");

        const TablePush push{m_skyData};
        drawTable(commands, m_environment[0], m_environmentPipeline, &push, sizeof(push));

        IblPush iblPush;
        iblPush.environment[0] = m_graph->getTextureIndex(m_environment[0]);

        for(uint32_t level = 1; level < k_environmentLevels; ++level)
        {
            const DownsamplePush downsamplePush{iblPush.environment[level - 1], static_cast<float>(k_environmentSize >> level)};
            drawTable(commands, m_environment[level], m_downsamplePipeline, &downsamplePush, sizeof(downsamplePush));

            iblPush.environment[level] = m_graph->getTextureIndex(m_environment[level]);
        }

        drawTable(commands, m_ibl, m_iblPipeline, &iblPush, sizeof(iblPush));
    }

    void SkyRenderer::drawCloudShadow(gpu::CommandList& commands, const math::Vec2& origin)
    {
        gpu::GpuZone zone(commands, "Cloud shadow");

        CloudShadowPush push;
        push.sky = m_skyData;
        push.origin = origin;
        push.size = k_cloudShadowSize;
        push.resolution = static_cast<float>(k_cloudShadowResolution);

        drawTable(commands, m_cloudShadow, m_cloudShadowPipeline, &push, sizeof(push));
    }

    void SkyRenderer::updateLighting(gpu::CommandList& commands)
    {
        m_lighting = {};
        m_skyData = 0;
        m_cloudsActive = false;
        m_cloudsDrawn = false;

        if(!m_scene || !m_camera || !m_graph)
            return;

        const math::Mat4 viewProjection = m_camera->getProjectionMatrix() * m_camera->getViewMatrix();
        const components::Sky* found = findSky(*m_scene);

        if(!found)
        {
            m_cloudHistory = false;
            m_previousViewProjection = viewProjection;
            return;
        }

        const components::Sky sky = sanitize(*found);
        const Sun sun = findSun(*m_scene);

        m_windDirection = sky.windDirection;
        m_windSpeed = sky.windSpeed;

        const math::Vec3 cameraPosition = m_camera->getPosition();
        const float altitude = std::clamp(cameraPosition.y * 0.001f, k_minAltitude, k_maxAltitude);
        const float angularRadius = math::radians(sky.sunDiskSize) * 0.5f;
        const float solidAngle = 2.0f * math::k_pi * (1.0f - std::cos(angularRadius));
        const bool hasClouds = (sky.cloudCoverage > 0.0f && sky.cloudDensity > 0.0f) || sky.highClouds > 0.0f;

        resizeClouds();

        const gpu::Extent2D colorExtent = m_graph->getExtent(m_color);
        m_cloudsActive = hasClouds && m_visible && colorExtent.width > 0 && colorExtent.height > 0;

        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(SkyGpuData), 16);

        if(!memory.valid())
            return;

        const bool atmosphereChanged = !m_baked.atmosphere || sky.haze != m_baked.sky.haze || sky.sunDiskSize != m_baked.sky.sunDiskSize;
        const bool scatteringChanged = atmosphereChanged || sky.groundColor != m_baked.sky.groundColor;
        const bool skyViewChanged = scatteringChanged || !m_baked.skyView || std::abs(sun.direction.y - m_baked.sunDirection.y) > 1e-6f || std::abs(altitude - m_baked.altitude) > m_baked.altitude * 0.01f;
        const bool cloudsChanged = sky.cloudCoverage != m_baked.sky.cloudCoverage || sky.cloudDensity != m_baked.sky.cloudDensity || sky.cloudAltitude != m_baked.sky.cloudAltitude || sky.highClouds != m_baked.sky.highClouds;
        const bool sunMoved = differs(sun.direction, m_baked.sunDirection, 1e-6f);
        const float shadowTexel = k_cloudShadowSize / static_cast<float>(k_cloudShadowResolution);
        const math::Vec2 shadowOrigin = math::Vec2(std::round(cameraPosition.x / shadowTexel), std::round(cameraPosition.z / shadowTexel)) * shadowTexel;

        const bool iblDue = hasClouds && (m_time - m_baked.iblTime >= k_iblInterval || differs(cameraPosition, m_baked.cameraPosition, k_iblCameraStep) || shadowOrigin != m_baked.shadowOrigin);
        const bool iblChanged = skyViewChanged || cloudsChanged || sunMoved || iblDue || !m_baked.ibl;

        if(m_cloudsActive)
            m_cloudTarget ^= 1u;

        SkyGpuData data;
        data.inverseViewProjection = math::inverse(viewProjection);
        data.previousViewProjection = m_previousViewProjection;
        data.cameraPosition = cameraPosition;
        data.cameraAltitude = altitude;
        data.sunDirection = sun.direction;
        data.sunAngularRadius = angularRadius;
        data.luminanceScale = sun.illuminance * (m_camera->getExposureScale() / k_tableScale);
        data.haze = sky.haze;
        data.groundColor = sky.groundColor;
        data.sunDiskScale = k_tableScale / solidAngle;
        data.cloudOffset = m_cloudOffset;
        data.cirrusOffset = m_cirrusOffset;
        data.cloudExtent = {static_cast<float>(m_cloudExtent.width), static_cast<float>(m_cloudExtent.height)};
        data.cloudBottom = sky.cloudAltitude * 0.001f;
        data.cloudTop = data.cloudBottom + k_cloudThickness;
        data.cloudCoverage = sky.cloudDensity > 0.0f ? sky.cloudCoverage : 0.0f;
        data.cloudDensity = sky.cloudDensity;
        data.cirrusAmount = sky.highClouds;
        data.time = m_time;
        const float steadyWeight = std::pow(k_historyWeight, std::clamp(m_frameSeconds * 60.0f, 0.25f, 16.0f));

        data.historyWeight = !m_cloudHistory ? 0.0f : (cloudsChanged || sunMoved || scatteringChanged ? std::min(steadyWeight, k_changedHistoryWeight) : steadyWeight);
        data.aerialPerspective = m_settings.aerialPerspective ? 1.0f : 0.0f;
        data.frameIndex = m_frame++;
        data.cloudSteps = cloudSteps(m_settings.cloudQuality);
        data.transmittanceTexture = m_graph->getTextureIndex(m_transmittance);
        data.multiScatteringTexture = m_graph->getTextureIndex(m_multiScattering);
        data.skyViewTexture = m_graph->getTextureIndex(m_skyView);
        data.ambientTexture = m_graph->getTextureIndex(m_ambient);
        data.noiseTexture = m_graph->getTextureIndex(m_noise);
        data.cloudTexture = m_cloudsActive ? m_graph->getTextureIndex(m_clouds[m_cloudTarget]) : SkyLighting::k_noTexture;
        data.cloudHistoryTexture = m_graph->getTextureIndex(m_clouds[m_cloudTarget ^ 1u]);
        data.depthTexture = m_graph->getTextureIndex(m_depth);

        std::memcpy(memory.data, &data, sizeof(data));
        m_skyData = memory.deviceAddress;
        m_previousViewProjection = viewProjection;

        const TablePush push{m_skyData};

        if(!m_noiseReady)
            m_noiseReady = drawTable(commands, m_noise, m_noisePipeline, &push, sizeof(push));

        if(skyViewChanged)
        {
            gpu::GpuZone zone(commands, "Sky tables");

            if(atmosphereChanged)
                drawTable(commands, m_transmittance, m_transmittancePipeline, &push, sizeof(push));

            if(scatteringChanged)
                drawTable(commands, m_multiScattering, m_multiScatteringPipeline, &push, sizeof(push));

            drawTable(commands, m_skyView, m_skyViewPipeline, &push, sizeof(push));
            drawTable(commands, m_ambient, m_ambientPipeline, &push, sizeof(push));
        }

        if(iblChanged)
        {
            drawEnvironment(commands);

            if(hasClouds)
                drawCloudShadow(commands, shadowOrigin);

            m_baked.iblTime = m_time;
            m_baked.cameraPosition = cameraPosition;
            m_baked.shadowOrigin = shadowOrigin;
        }

        m_baked.sky = sky;
        m_baked.sunDirection = sun.direction;
        m_baked.atmosphere = true;
        m_baked.skyView = true;
        m_baked.ibl = true;

        if(skyViewChanged)
            m_baked.altitude = altitude;

        m_lighting.active = true;
        m_lighting.iblTexture = m_graph->getTextureIndex(m_ibl);
        m_lighting.iblScale = sun.illuminance / k_tableScale;
        m_lighting.sunTransmittance = computeSunTransmittance(altitude, sun.direction.y, sky.haze, angularRadius);

        if(hasClouds)
        {
            m_lighting.cloudShadowTexture = m_graph->getTextureIndex(m_cloudShadow);
            m_lighting.cloudShadowOrigin = m_baked.shadowOrigin;
            m_lighting.cloudShadowScale = 1.0f / k_cloudShadowSize;
        }
    }

    void SkyRenderer::drawClouds(gpu::CommandList& commands)
    {
        if(m_skyData == 0 || !m_cloudsActive)
        {
            m_cloudHistory = false;
            return;
        }

        const TablePush push{m_skyData};

        m_cloudsDrawn = drawTable(commands, m_clouds[m_cloudTarget], m_cloudPipeline, &push, sizeof(push));
        m_cloudHistory = m_cloudsDrawn;
    }

    void SkyRenderer::drawSky(gpu::CommandList& commands)
    {
        const gpu::Extent2D extent = m_graph->getExtent(m_color);
        const bool drawn = m_skyData != 0 && m_visible && (!m_cloudsActive || m_cloudsDrawn);

        m_hazeDrawn = drawn && m_settings.aerialPerspective;
        m_hazeSaved = m_hazeDrawn && m_savesHaze;
        m_graph->resizeTarget(m_hazeOpacity, m_hazeSaved ? extent : gpu::Extent2D{1, 1});

        if(!drawn)
            return;

        const gpu::TextureHandle haze = m_graph->getTexture(m_hazeOpacity);
        std::vector<gpu::ColorAttachment> colors{{m_graph->getTexture(m_color), std::nullopt}};

        m_hazeSaved = m_hazeSaved && haze.valid();

        if(m_hazeSaved)
            colors.push_back({haze, gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f}});

        if(!commands.beginRendering(colors))
        {
            m_hazeSaved = false;
            return;
        }

        CompositePush push{};
        push.sky = m_skyData;
        push.extent = {static_cast<float>(extent.width), static_cast<float>(extent.height)};
        push.probes = m_probeData;
        push.hasProbes = m_probeData != 0 ? 1 : 0;

        commands.bindPipeline(m_hazeSaved ? m_compositeHazePipeline : m_compositePipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
        commands.endRendering();

        if(m_hazeSaved)
            commands.transition(haze, gpu::TextureState::Sampled);
    }
} //namespace vlx::engine
