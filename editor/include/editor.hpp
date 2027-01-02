#ifndef VLX_EDITOR_EDITOR_HPP
#define VLX_EDITOR_EDITOR_HPP

#include "decal_placer.hpp"
#include "editor_settings.hpp"
#include "editor_ui.hpp"
#include "history/history.hpp"
#include "light_probe_fill.hpp"
#include "play_session.hpp"
#include "project_scripts.hpp"
#include "scene_document.hpp"
#include "scene_selection.hpp"
#include "shader/scene_shaders.hpp"
#include "stats_data.hpp"
#include "vs_code.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/camera.hpp"
#include "engine/model_loader.hpp"
#include "engine/pipelines.hpp"
#include "engine/scene.hpp"
#include "engine/scene_renderer.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/settings/settings_layers.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/math.hpp"
#include "vellumix/platform/window.hpp"
#include "vellumix/project/project.hpp"

#include <filesystem>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace vlx::editor
{
    class Editor
    {
    public:
        static std::unique_ptr<Editor> create(gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, platform::Window& window, engine::AssetStore& assets, engine::ModelLoader& models, engine::assets::AssetDatabase& assetDatabase, engine::FileStreamer& streamer, core::ThreadPool& threadPool, const engine::script::ScriptRegistry& scripts, engine::SettingsLayers& settingsLayers, std::filesystem::path layoutFile, std::filesystem::path areasFile);
        ~Editor();
        Editor(const Editor&) = delete;
        Editor& operator=(const Editor&) = delete;

        void setScene(engine::Scene* scene);
        void setProject(project::Project* project);
        void setViewport(graph::TargetHandle target);
        void setFixedViewportSize(std::optional<gpu::Extent2D> size);
        gpu::Extent2D getViewportSize() const;
        void setCamera(const engine::Camera* camera);
        void setSceneRenderer(engine::SceneRenderer* sceneRenderer);
        void setPipelines(engine::Pipelines* pipelines);
        void setPlaySession(PlaySession* session);
        void setScripts(ProjectScripts* scripts);

        void update();
        void renderPreviews(gpu::CommandList& commands);
        void render(gpu::CommandList& commands);

        bool isViewportVisible() const;
        bool isViewportHovered() const;
        engine::Entity getSelected() const;
        void setSelected(engine::Entity entity);

        struct PickRequest
        {
            uint32_t x{0};
            uint32_t y{0};
        };

        struct Visit
        {
            math::Vec3 center{0.0f};
            float radius{0.0f};
        };

        std::optional<PickRequest> takePickRequest();
        bool takeFocusRequest();
        std::optional<Visit> takeVisit();
        std::optional<WorldView> takeStartView();

        const EditorSettings& getSettings() const;
        void setSettings(const EditorSettings& settings);
        void setExposure(float ev100);

        engine::Scene* getScene() const;
        SceneDocument& getDocument();
        const SceneDocument& getDocument() const;
        history::History& getHistory();
        LightProbeFill& getLightProbeFill();
        DecalPlacer& getDecalPlacer();
        EditorUi& getUi();

        bool importModel(const std::filesystem::path& path);
        void finishLoading();
        void sharpenTextures();
        bool isSharpeningTextures() const;
        bool isCompilingShaders() const;
        bool isBuildingScripts() const;
        bool isLoadingCells() const;
        bool isLoadingFarVersions() const;
        bool isLoadingModels() const;
        bool arePipelinesReady() const;
        const engine::PlayedWorld* getPlayedWorld() const;
        const engine::TextureStreamingStats& getTextureStreamingStats() const;

        void openDefaultScene();
        void openScene(const std::filesystem::path& path);
        const std::filesystem::path& getScenePath() const;
        void clearScene();
        bool hasUnsavedWork() const;
        void requestQuit();
        void requestRestart();
        bool isQuitting() const;
        bool isRestarting() const;
        bool isPlaying() const;
        bool hasGameInput() const;
        const platform::Input& getGameInput() const;
        engine::Entity getGameCamera() const;

        void switchScene(engine::Scene* scene);

    private:
        Editor(platform::Window& window, gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, engine::AssetStore& assets, engine::ModelLoader& models, engine::assets::AssetDatabase& assetDatabase, engine::FileStreamer& streamer, core::ThreadPool& threadPool, engine::SettingsLayers& settingsLayers, std::filesystem::path areasFile);

        bool importModel(const std::filesystem::path& path, engine::ModelLoader::AddedCallback onAdded);

        void connectUi();
        void openSource(const std::filesystem::path& file, uint32_t line = 0);
        void addChosenModel(const std::filesystem::path& path);
        void updatePlay();
        void requestPlay();
        void togglePlay();
        void updatePlayedWorld();
        void removeLost();
        void updateMouseLock();
        void applySceneReplaced();
        void openLightProbes();
        void updateCells();
        void visit(math::Vec2 world);
        void updateShaders();
        void saveLightProbes();
        void updateTitle();
        void applyDisplaySettings();

        platform::Window& m_window;
        engine::AssetStore& m_assets;
        engine::ModelLoader& m_models;
        const engine::assets::AssetDatabase& m_assetDatabase;
        gpu::Swapchain& m_swapchain;
        graph::RenderGraph& m_renderGraph;
        core::CpuProfiler& m_profiler;

        engine::SettingsLayers& m_settingsLayers;
        EditorSettings m_settings;
        bool m_settingsChanged{false};
        SceneSelection m_selection;
        DecalPlacer m_decalPlacer;
        history::History m_history;
        history::History m_editHistory;
        StatsData m_statsData;
        SceneDocument m_document;
        LightProbeFill m_probeFill;
        SceneShaders m_sceneShaders;
        uint64_t m_shaderRevision{0};
        VsCode m_vsCode;
        const project::Project* m_project{nullptr};
        std::unique_ptr<EditorUi> m_ui;
        std::string m_title;

        engine::SceneRenderer* m_sceneRenderer{nullptr};
        engine::Pipelines* m_pipelines{nullptr};
        PlaySession* m_playSession{nullptr};
        const engine::Camera* m_camera{nullptr};
        uint64_t m_playedRevision{0};
        ProjectScripts* m_scripts{nullptr};
        bool m_playToggled{false};
        bool m_playWanted{false};
        bool m_mouseLocked{false};

        graph::TargetHandle m_viewport;
        std::optional<PickRequest> m_pickRequest;
        bool m_focusRequested{false};
        bool m_focusAfterPick{false};
        std::optional<Visit> m_visit;
        bool m_wasFocused{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_HPP
