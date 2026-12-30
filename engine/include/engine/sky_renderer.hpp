#ifndef VLX_ENGINE_SKY_RENDERER_HPP
#define VLX_ENGINE_SKY_RENDERER_HPP

#include "engine/camera.hpp"
#include "engine/components/sky.hpp"
#include "engine/scene.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    enum class CloudQuality : uint32_t
    {
        Low,
        Medium,
        High
    };

    struct SkySettings
    {
        CloudQuality cloudQuality{CloudQuality::Medium};
        bool aerialPerspective{true};

        bool operator==(const SkySettings&) const = default;
    };

    struct SkyLighting
    {
        static constexpr uint32_t k_noTexture = 0xFFFFFFFFu;

        bool active{false};
        uint32_t iblTexture{k_noTexture};
        math::Vec3 iblScale{0.0f};
        math::Vec3 sunTransmittance{1.0f};
        uint32_t cloudShadowTexture{k_noTexture};
        math::Vec2 cloudShadowOrigin{0.0f};
        float cloudShadowScale{0.0f};
    };

    class SkyRenderer
    {
    public:
        static std::unique_ptr<SkyRenderer> create(gpu::Format colorFormat);
        void preparePipelines(gpu::Device& device) const;

        SkyRenderer(const SkyRenderer&) = delete;
        SkyRenderer& operator=(const SkyRenderer&) = delete;

        void addLightingPasses(graph::RenderGraph& graph);
        void addSkyPasses(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth);

        void setScene(Scene* scene);
        void setCamera(const Camera* camera);
        void resetHistory();

        void advance(float seconds);

        void setVisible(bool visible);
        bool isVisible() const;

        void setSettings(const SkySettings& settings);
        const SkySettings& getSettings() const;

        const SkyLighting& getLighting() const;

        void setProbeData(uint64_t address);

        void setHazeSaving(bool enabled);
        uint32_t getHazeTexture() const;
        uint64_t getHazeData() const;

        static constexpr uint32_t k_environmentLevels = 5;

    private:
        struct Sun
        {
            math::Vec3 direction{0.0f, 1.0f, 0.0f};
            math::Vec3 illuminance{0.0f};
        };

        struct Baked
        {
            components::Sky sky;
            math::Vec3 sunDirection{0.0f};
            math::Vec3 cameraPosition{0.0f};
            math::Vec2 shadowOrigin{0.0f};
            float altitude{0.0f};
            float iblTime{0.0f};
            bool atmosphere{false};
            bool skyView{false};
            bool ibl{false};
        };

        SkyRenderer() = default;

        void updateLighting(gpu::CommandList& commands);
        void drawClouds(gpu::CommandList& commands);
        void drawSky(gpu::CommandList& commands);

        const components::Sky* findSky(Scene& scene);
        Sun findSun(Scene& scene) const;
        void resizeClouds();
        bool drawTable(gpu::CommandList& commands, graph::TargetHandle target, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize);
        void drawEnvironment(gpu::CommandList& commands);
        void drawCloudShadow(gpu::CommandList& commands, const math::Vec2& origin);

        Scene* m_scene{nullptr};
        const Camera* m_camera{nullptr};
        graph::RenderGraph* m_graph{nullptr};

        graph::TargetHandle m_color;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_transmittance;
        graph::TargetHandle m_multiScattering;
        graph::TargetHandle m_skyView;
        graph::TargetHandle m_ambient;
        graph::TargetHandle m_noise;
        graph::TargetHandle m_ibl;
        graph::TargetHandle m_cloudShadow;
        graph::TargetHandle m_hazeOpacity;
        std::array<graph::TargetHandle, k_environmentLevels> m_environment;
        std::array<graph::TargetHandle, 2> m_clouds;

        gpu::GraphicsPipelineDesc m_transmittancePipeline;
        gpu::GraphicsPipelineDesc m_multiScatteringPipeline;
        gpu::GraphicsPipelineDesc m_skyViewPipeline;
        gpu::GraphicsPipelineDesc m_ambientPipeline;
        gpu::GraphicsPipelineDesc m_noisePipeline;
        gpu::GraphicsPipelineDesc m_environmentPipeline;
        gpu::GraphicsPipelineDesc m_downsamplePipeline;
        gpu::GraphicsPipelineDesc m_iblPipeline;
        gpu::GraphicsPipelineDesc m_cloudPipeline;
        gpu::GraphicsPipelineDesc m_cloudShadowPipeline;
        gpu::GraphicsPipelineDesc m_compositePipeline;
        gpu::GraphicsPipelineDesc m_compositeHazePipeline;

        SkySettings m_settings;
        SkyLighting m_lighting;
        Baked m_baked;
        math::Mat4 m_previousViewProjection{1.0f};
        math::Vec2 m_cloudOffset{0.0f};
        math::Vec2 m_cirrusOffset{0.0f};
        gpu::Extent2D m_cloudExtent;
        uint64_t m_skyData{0};
        uint64_t m_probeData{0};
        float m_time{0.0f};
        float m_frameSeconds{0.0f};
        float m_windDirection{0.0f};
        float m_windSpeed{0.0f};
        uint32_t m_frame{0};
        uint32_t m_cloudTarget{0};
        bool m_cloudsActive{false};
        bool m_cloudsDrawn{false};
        bool m_cloudHistory{false};
        bool m_noiseReady{false};
        bool m_visible{true};
        bool m_savesHaze{false};
        bool m_hazeSaved{false};
        bool m_hazeDrawn{false};
        bool m_warnedExtraSkies{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SKY_RENDERER_HPP
