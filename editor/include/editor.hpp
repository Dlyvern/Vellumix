#ifndef VLX_EDITOR_EDITOR_HPP
#define VLX_EDITOR_EDITOR_HPP

#include "editor_settings.hpp"
#include "editor_ui.hpp"
#include "history/history.hpp"
#include "play_session.hpp"
#include "scene_document.hpp"
#include "scene_selection.hpp"
#include "settings_file.hpp"
#include "stats_data.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/camera.hpp"
#include "engine/model_loader.hpp"
#include "engine/scene.hpp"
#include "engine/script/script_registry.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/window.hpp"
#include "vellumix/project/project.hpp"

#include <filesystem>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace vlx::editor
{
    class Editor
    {
    public:
        static std::unique_ptr<Editor> create(gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, platform::Window& window, engine::AssetStore& assets, engine::ModelLoader& models, engine::assets::AssetDatabase& assetDatabase, const engine::script::ScriptRegistry& scripts, std::filesystem::path layoutFile, std::filesystem::path settingsFile);
        ~Editor();
        Editor(const Editor&) = delete;
        Editor& operator=(const Editor&) = delete;

        void setScene(engine::Scene* scene);
        void setProject(project::Project* project);
        void setViewport(graph::TargetHandle target);
        void setFixedViewportSize(std::optional<gpu::Extent2D> size);
        gpu::Extent2D getViewportSize() const;
        void setCamera(const engine::Camera* camera);
        void setSceneRenderer(const engine::SceneRenderer* sceneRenderer);
        void setPlaySession(PlaySession* session);

        void update();
        void render(gpu::CommandList& commands);

        bool isViewportHovered() const;
        engine::Entity getSelected() const;
        void setSelected(engine::Entity entity);

        struct PickRequest
        {
            uint32_t x{0};
            uint32_t y{0};
        };

        std::optional<PickRequest> takePickRequest();
        bool takeFocusRequest();

        const EditorSettings& getSettings() const;
        void setSettings(const EditorSettings& settings);
        void setExposure(float ev100);

        engine::Scene* getScene() const;
        history::History& getHistory();

        bool importModel(const std::filesystem::path& path);
        void finishLoading();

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
        Editor(platform::Window& window, gpu::Device& device, gpu::Swapchain& swapchain, graph::RenderGraph& renderGraph, core::CpuProfiler& profiler, engine::AssetStore& assets, engine::ModelLoader& models, engine::assets::AssetDatabase& assetDatabase, std::filesystem::path settingsFile);

        static void addModel(engine::Scene& scene, const engine::Model& model, const std::string& name);

        void connectUi();
        void updatePlay();
        void togglePlay();
        void updateMouseLock();
        void applySceneReplaced();
        void updateTitle();
        void applyDisplaySettings();

        platform::Window& m_window;
        engine::ModelLoader& m_models;
        gpu::Swapchain& m_swapchain;
        graph::RenderGraph& m_renderGraph;
        core::CpuProfiler& m_profiler;

        EditorSettings m_settings;
        SettingsFile m_settingsFile;
        bool m_settingsChanged{false};
        SceneSelection m_selection;
        history::History m_history;
        history::History m_editHistory;
        StatsData m_statsData;
        SceneDocument m_document;
        std::unique_ptr<EditorUi> m_ui;
        std::string m_title;

        PlaySession* m_playSession{nullptr};
        bool m_playToggled{false};
        bool m_mouseLocked{false};

        graph::TargetHandle m_viewport;
        std::optional<PickRequest> m_pickRequest;
        bool m_focusRequested{false};
        bool m_focusAfterPick{false};
        bool m_wasFocused{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_HPP
