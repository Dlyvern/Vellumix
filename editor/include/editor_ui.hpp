#ifndef VLX_EDITOR_EDITOR_UI_HPP
#define VLX_EDITOR_EDITOR_UI_HPP

#include "content_browser_view.hpp"
#include "editor_settings.hpp"
#include "file_menu.hpp"
#include "gizmo.hpp"
#include "hierarchy_view.hpp"
#include "history/history.hpp"
#include "import_dialog.hpp"
#include "inspector_view.hpp"
#include "layout_file.hpp"
#include "light_probe_fill.hpp"
#include "material_tabs.hpp"
#include "new_material_dialog.hpp"
#include "play_session.hpp"
#include "scene_dialogs.hpp"
#include "scene_document.hpp"
#include "scene_selection.hpp"
#include "settings_dialog.hpp"
#include "stats_data.hpp"
#include "stats_view.hpp"
#include "texture_tab.hpp"
#include "viewport_view.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/camera.hpp"
#include "engine/model_loader.hpp"
#include "engine/scene_renderer.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/settings/settings_layers.hpp"
#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/window.hpp"
#include "vellumix/project/project.hpp"
#include "vellumix/ui/action.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/dock_area.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/menu_bar.hpp"
#include "vellumix/ui/root.hpp"
#include "vellumix/ui/title_bar.hpp"
#include "vellumix/ui/ui_renderer.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace vlx::editor
{
    struct EditorUiDesc
    {
        gpu::Device& device;
        const gpu::Swapchain& swapchain;
        platform::Window& window;
        graph::RenderGraph& renderGraph;
        engine::AssetStore& assets;
        engine::ModelLoader& models;
        engine::assets::AssetDatabase& assetDatabase;
        core::ThreadPool& threadPool;
        const engine::script::ScriptRegistry& scripts;
        SceneSelection& selection;
        history::History& history;
        SceneDocument& document;
        LightProbeFill& probeFill;
        EditorSettings& settings;
        engine::SettingsLayers& settingsLayers;
        StatsData& stats;
        std::filesystem::path layoutFile;
    };

    class EditorUi
    {
    public:
        static std::unique_ptr<EditorUi> create(const EditorUiDesc& desc);
        EditorUi(const EditorUi&) = delete;
        EditorUi& operator=(const EditorUi&) = delete;

        void setTitle(const std::string& title);
        void setProject(const project::Project* project);
        void setViewport(graph::TargetHandle target);
        void setFixedViewportSize(std::optional<gpu::Extent2D> size);
        void setCamera(const engine::Camera* camera);
        void setSceneRenderer(const engine::SceneRenderer* sceneRenderer);
        void setPlayState(PlayState state);

        bool isViewportVisible() const;
        bool isViewportHovered() const;
        bool isInteracting() const;
        bool isEditingSelection() const;
        bool isSettingsOpen() const;
        bool hasGameInput() const;
        bool hasFreeCamera() const;
        void finishEditing();
        void askToSaveMaterials(std::function<void()> onAnswered);
        bool isAskingToSave() const;

        void update();
        void renderPreviews(gpu::CommandList& commands);
        void render(gpu::CommandList& commands);

        std::function<void()> onFixedViewportSizeReset;
        std::function<void()> onDisplayChanged;
        std::function<void()> onSettingsChanged;
        std::function<void()> onRestartRequested;
        std::function<void()> onFocusRequested;
        std::function<void(const std::filesystem::path&)> onModelChosen;
        std::function<void(uint32_t x, uint32_t y, bool focuses)> onPicked;
        std::function<void()> onPlayToggled;
        std::function<void()> onPauseToggled;
        std::function<void()> onStepRequested;

    private:
        enum class InputTarget
        {
            Game,
            Panels,
            FreeCamera
        };

        EditorUi(const EditorUiDesc& desc, float scale, std::unique_ptr<ui::UiRenderer> renderer, std::unique_ptr<ui::Font> font, std::unique_ptr<ui::Font> titleFont);

        void addPlayActions();
        void addPanels(const EditorUiDesc& desc);
        void addSettings(const EditorUiDesc& desc);
        void addPlayBar(ui::Widget& content);
        void addFileMenu(ui::MenuBar& bar, SceneDocument& document);
        void addEditMenu(ui::MenuBar& bar);
        void addGizmoActions(ui::Menu& menu);
        void addViewMenu(ui::MenuBar& bar);
        void addPlayMenu(ui::MenuBar& bar);

        void loadLayout();
        void showGizmoState();
        void updatePanels();
        void updateActions();
        history::History& getActiveHistory();
        void collapseScenePanels();
        void setInputTarget(InputTarget target);
        void updateInputTarget(const platform::Input& input);
        bool hasGameCamera() const;

        void addToScene(const std::filesystem::path& model);
        void chooseImport(const std::filesystem::path& folder);
        void importFile(const std::filesystem::path& file, const std::filesystem::path& folder);

        platform::Window& m_window;
        const engine::ModelLoader& m_models;
        engine::assets::AssetDatabase& m_assetDatabase;
        SceneSelection& m_selection;
        history::History& m_history;
        const LightProbeFill& m_probeFill;
        EditorSettings& m_settings;
        LayoutFile m_layoutFile;
        std::string m_defaultLayout;
        float m_scale{1.0f};
        std::unique_ptr<ui::UiRenderer> m_renderer;
        std::unique_ptr<ui::Font> m_font;
        std::unique_ptr<ui::Font> m_titleFont;
        ui::Canvas m_canvas;
        ui::Root m_root;
        ui::TitleBar* m_titleBar{nullptr};
        ui::DockArea* m_dock{nullptr};

        ui::DockPanel* m_viewportPanel{nullptr};
        ui::DockPanel* m_hierarchyPanel{nullptr};
        ui::DockPanel* m_inspectorPanel{nullptr};
        ui::DockPanel* m_statsPanel{nullptr};
        ui::DockPanel* m_browserPanel{nullptr};

        ViewportView* m_viewport{nullptr};
        HierarchyView* m_hierarchy{nullptr};
        InspectorView* m_inspector{nullptr};
        StatsView* m_stats{nullptr};
        ContentBrowserView* m_browser{nullptr};
        ImportDialog* m_importDialog{nullptr};
        NewMaterialDialog* m_newMaterialDialog{nullptr};
        std::optional<std::filesystem::path> m_importFolder;
        SettingsDialog* m_settingsDialog{nullptr};
        ui::Dialog* m_restartDialog{nullptr};
        ui::ComboBox* m_viewMode{nullptr};

        ui::Action* m_saveMaterial{nullptr};
        ui::Action* m_undo{nullptr};
        ui::Action* m_redo{nullptr};
        ui::Action* m_fixedSizeAction{nullptr};
        ui::Action* m_localAxes{nullptr};
        std::array<ui::Action*, 3> m_gizmoOperations{};

        std::optional<PlayState> m_playState;
        ui::Action* m_play{nullptr};
        ui::Action* m_pause{nullptr};
        ui::Action* m_step{nullptr};
        ui::Button* m_playButton{nullptr};
        ui::Button* m_pauseButton{nullptr};
        ui::Button* m_stepButton{nullptr};

        ui::Action* m_freeCamera{nullptr};
        ui::Label* m_inputLabel{nullptr};
        InputTarget m_inputTarget{InputTarget::FreeCamera};
        bool m_sendsGameInput{false};

        std::optional<FileMenu> m_fileMenu;
        std::optional<SceneDialogs> m_dialogs;
        std::optional<MaterialTabs> m_materials;
        std::optional<TextureTab> m_texture;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_UI_HPP
