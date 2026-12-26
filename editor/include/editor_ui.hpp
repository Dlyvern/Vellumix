#ifndef VLX_EDITOR_EDITOR_UI_HPP
#define VLX_EDITOR_EDITOR_UI_HPP

#include "content_browser_view.hpp"
#include "editor_settings.hpp"
#include "file_menu.hpp"
#include "gizmo.hpp"
#include "hierarchy_view.hpp"
#include "history/history.hpp"
#include "inspector_view.hpp"
#include "layout_file.hpp"
#include "preferences_view.hpp"
#include "scene_dialogs.hpp"
#include "scene_document.hpp"
#include "scene_selection.hpp"
#include "stats_data.hpp"
#include "stats_view.hpp"
#include "viewport_view.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/camera.hpp"
#include "engine/model_loader.hpp"
#include "engine/scene_renderer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/window.hpp"
#include "vellumix/project/project.hpp"
#include "vellumix/ui/action.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/dock_area.hpp"
#include "vellumix/ui/font.hpp"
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
        SceneSelection& selection;
        history::History& history;
        SceneDocument& document;
        EditorSettings& settings;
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

        bool isViewportHovered() const;
        bool isInteracting() const;
        void finishEditing();

        void update();
        void render(gpu::CommandList& commands);

        std::function<void()> onFixedViewportSizeReset;
        std::function<void()> onDisplayChanged;
        std::function<void()> onFocusRequested;
        std::function<void(const std::filesystem::path&)> onModelChosen;
        std::function<void(uint32_t x, uint32_t y, bool focuses)> onPicked;

    private:
        EditorUi(const EditorUiDesc& desc, float scale, std::unique_ptr<ui::UiRenderer> renderer, std::unique_ptr<ui::Font> font, std::unique_ptr<ui::Font> titleFont);

        void addPanels(const EditorUiDesc& desc);
        void addFileMenu(ui::MenuBar& bar, SceneDocument& document);
        void addEditMenu(ui::MenuBar& bar);
        void addGizmoActions(ui::Menu& menu);
        void addViewMenu(ui::MenuBar& bar);

        void loadLayout();
        void showGizmoState();
        void updatePanels();

        platform::Window& m_window;
        history::History& m_history;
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

        ui::DockPanel* m_hierarchyPanel{nullptr};
        ui::DockPanel* m_inspectorPanel{nullptr};
        ui::DockPanel* m_statsPanel{nullptr};
        ui::DockPanel* m_browserPanel{nullptr};
        ui::DockPanel* m_preferencesPanel{nullptr};

        ViewportView* m_viewport{nullptr};
        HierarchyView* m_hierarchy{nullptr};
        InspectorView* m_inspector{nullptr};
        StatsView* m_stats{nullptr};
        ContentBrowserView* m_browser{nullptr};
        PreferencesView* m_preferences{nullptr};

        ui::Action* m_undo{nullptr};
        ui::Action* m_redo{nullptr};
        ui::Action* m_fixedSizeAction{nullptr};
        ui::Action* m_localAxes{nullptr};
        std::array<ui::Action*, 3> m_gizmoOperations{};
        std::optional<FileMenu> m_fileMenu;
        std::optional<SceneDialogs> m_dialogs;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_UI_HPP
