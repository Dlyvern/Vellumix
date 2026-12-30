#ifndef VLX_ENGINE_SCREEN_RAYS_HPP
#define VLX_ENGINE_SCREEN_RAYS_HPP

#include "engine/camera.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class SceneSurface;

    class ScreenRays
    {
    public:
        static constexpr uint32_t k_levelCount = 6;

        struct Data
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
            uint32_t motionTexture{0};
            uint32_t mirrorTexture{0};
            uint32_t diffuseTexture{0};
            uint32_t softLightTexture{0};
            uint32_t hitTexture{0};
            uint32_t rayTexture{0};
            uint32_t resultTexture{0};
            uint32_t lengthTexture{0};
            uint32_t oldHistoryTexture{0};
            uint32_t oldSurfaceTexture{0};
            uint32_t newHistoryTexture{0};
            uint32_t newSurfaceTexture{0};
            uint32_t levels[k_levelCount]{};
        };

        static std::unique_ptr<ScreenRays> create();
        static gpu::GraphicsPipelineDesc makePipeline(const char* fragmentShader, gpu::Format colorFormat);
        void preparePipelines(gpu::Device& device) const;

        void createTargets(graph::RenderGraph& graph, graph::TargetHandle color, graph::TargetHandle depth, const SceneSurface& surface);
        void setMotion(graph::TargetHandle motion);
        std::vector<graph::TargetHandle> getReadTargets() const;

        void prepareTargets();
        void releaseTargets();

        gpu::Extent2D getExtent() const;

        Data makeCameraData(const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection) const;
        [[nodiscard]] bool begin(gpu::CommandList& commands, const Camera& camera, const math::Vec2& jitter, const math::Vec3& sunDirection);
        Data makeData(uint32_t rayStep, uint32_t workStep, bool hasHistory) const;
        static uint64_t write(gpu::CommandList& commands, const Data& data);

        static gpu::Extent2D shrink(gpu::Extent2D extent, uint32_t step);
        void resize(std::span<const graph::TargetHandle> targets, gpu::Extent2D extent) const;
        [[nodiscard]] bool draw(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const;
        void drawOnColor(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize) const;

    private:
        ScreenRays() = default;

        static math::Mat4 getCameraToWorld(const Camera& camera);

        graph::RenderGraph* m_graph{nullptr};
        const SceneSurface* m_surface{nullptr};
        graph::TargetHandle m_color;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_motion;
        std::array<graph::TargetHandle, k_levelCount> m_levels;

        gpu::GraphicsPipelineDesc m_depthPipeline;

        Data m_data;
        math::Mat4 m_viewProjection{1.0f};
        math::Mat4 m_cameraToWorld{1.0f};
        float m_exposure{0.0f};
        float m_exposureChange{0.0f};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCREEN_RAYS_HPP
