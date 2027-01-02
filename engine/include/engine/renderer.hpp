#ifndef VLX_ENGINE_RENDERER_HPP
#define VLX_ENGINE_RENDERER_HPP

#include "engine/pipelines.hpp"
#include "engine/scene_renderer.hpp"
#include "engine/settings/settings.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class LocalExposure;
    class MotionVectors;
    class TemporalAntiAliasing;

    class Renderer
    {
    public:
        static std::unique_ptr<Renderer> create(gpu::Device& device, graph::RenderGraph& graph, AssetStore& assets, FileStreamer& streamer, core::ThreadPool& threadPool, graph::TargetHandle output);
        ~Renderer();
        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;

        void setScene(Scene* scene);
        void setCamera(const Camera* camera);

        void setSettings(const Settings& settings);
        const Settings& getSettings() const;

        void setDebugView(DebugView view);
        DebugView getDebugView() const;

        void setEnabled(bool enabled);
        bool isEnabled() const;
        void holdPicture(bool hold);
        bool isPicturePaused() const;

        float adaptExposure(float seconds);
        void update(float seconds);
        void resetHistory();

        UpscalingMethod getUpscalingMethod() const;
        SceneRenderer& getSceneRenderer();
        Pipelines& getPipelines();

    private:
        Renderer(gpu::Device& device, graph::RenderGraph& graph);

        struct PictureSize
        {
            gpu::Extent2D color;
            gpu::Extent2D output;

            bool operator==(const PictureSize&) const = default;
        };

        void addPasses(graph::TargetHandle output);
        PictureSize getPictureSize() const;
        bool isHolding() const;
        void updateGroups();
        void preparePipelines() const;
        bool usesFsr() const;
        ColorGradingSettings findColorGrading() const;

        gpu::Device& m_device;
        graph::RenderGraph& m_graph;
        Scene* m_scene{nullptr};
        const Camera* m_camera{nullptr};
        std::unique_ptr<SceneRenderer> m_sceneRenderer;
        std::unique_ptr<SkyRenderer> m_skyRenderer;
        std::unique_ptr<AutoExposure> m_autoExposure;
        std::unique_ptr<Bloom> m_bloom;
        std::unique_ptr<LocalExposure> m_localExposure;
        std::unique_ptr<Tonemapper> m_tonemapper;
        std::unique_ptr<MotionVectors> m_motionVectors;
        std::unique_ptr<TemporalAntiAliasing> m_temporalAntiAliasing;
        std::unique_ptr<Upscaler> m_upscaler;
        std::unique_ptr<Pipelines> m_pipelines;
        graph::TargetHandle m_output;
        graph::TargetHandle m_color;
        graph::PassGroupHandle m_emptyPasses;
        graph::PassGroupHandle m_lightingPasses;
        graph::PassGroupHandle m_picturePasses;
        graph::PassGroupHandle m_outputPasses;
        Settings m_settings;
        DebugView m_debugView{DebugView::Lit};
        bool m_enabled{true};
        bool m_picturePaused{false};
        bool m_wantsHold{false};
        PictureSize m_lastPicture;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_RENDERER_HPP
