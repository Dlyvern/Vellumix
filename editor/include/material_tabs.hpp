#ifndef VLX_EDITOR_MATERIAL_TABS_HPP
#define VLX_EDITOR_MATERIAL_TABS_HPP

#include "asset_pictures.hpp"
#include "material_document.hpp"
#include "material_view.hpp"
#include "preview_view.hpp"
#include "shader/material_compiler.hpp"
#include "shader/scene_shaders.hpp"

#include "engine/material_preview_renderer.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/dock_area.hpp"
#include "vellumix/ui/root.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace vlx::editor
{
    struct MaterialTabsDesc
    {
        PreviewDesc preview;
        AssetPictures& pictures;
        MaterialCompiler& compiler;
        SceneShaders& sceneShaders;
        ui::Root& root;
        ui::DockArea& dock;
        ui::DockPanel& viewport;
    };

    class MaterialTabs
    {
    public:
        explicit MaterialTabs(const MaterialTabsDesc& desc);
        MaterialTabs(const MaterialTabs&) = delete;
        MaterialTabs& operator=(const MaterialTabs&) = delete;

        void open(const std::filesystem::path& material);
        void saveActive();
        void finishEditing();
        void reloadTextures();
        void askToSave(std::function<void()> onAnswered);

        void update(bool interacting);
        void endFrame(bool interacting);
        void renderPreviews(gpu::CommandList& commands);

        MaterialDocument* getActive() const;
        bool isVisible() const;
        bool isAsking() const;

        std::function<void()> onSaved;

    private:
        struct Tab
        {
            ui::DockPanel* panel{nullptr};
            MaterialView* view{nullptr};
        };

        void addDialogs();
        void addTab();
        void show(const Tab& tab);
        void remove(ui::DockPanel& panel);
        bool requestClose(ui::DockPanel& panel);
        void ask(std::vector<MaterialView*> views, std::function<void()> onAnswered);
        void saveAsked();
        void answer();
        void askToTurnNormal(MaterialView& view);
        bool save(MaterialView& view);
        void refreshChildren(const std::filesystem::path& parent);

        void updateCurrent();
        void updateRenderer();
        static std::string getTitle(const Tab& tab);

        MaterialTabsDesc m_desc;
        std::vector<Tab> m_tabs;
        bool m_active{false};

        std::unique_ptr<engine::MaterialPreviewRenderer> m_previewRenderer;
        bool m_hasPreview{false};

        ui::Dialog* m_changes{nullptr};
        ui::Dialog* m_message{nullptr};
        ui::Dialog* m_turnNormal{nullptr};
        ui::Button* m_turnNormalButton{nullptr};
        std::vector<MaterialView*> m_asked;
        std::function<void()> m_onAnswered;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_TABS_HPP
