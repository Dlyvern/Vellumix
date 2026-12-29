#ifndef VLX_EDITOR_MATERIAL_VIEW_HPP
#define VLX_EDITOR_MATERIAL_VIEW_HPP

#include "material_document.hpp"
#include "material_nodes.hpp"
#include "material_values.hpp"
#include "preview_view.hpp"
#include "texture_pictures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/material_preview_renderer.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/checkbox.hpp"
#include "vellumix/ui/dock_area.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vlx::editor
{
    class MaterialView : public ui::Widget
    {
    public:
        explicit MaterialView(const PreviewDesc& preview);

        void open(const std::filesystem::path& path);
        void refresh();
        void focusNodes();
        void showAllNodes();
        void finishEditing();
        void reloadTextures();

        void update(bool interacting);
        bool isPreviewRunning() const;
        void renderPreview(gpu::CommandList& commands, engine::MaterialPreviewRenderer& renderer);

        MaterialDocument& getDocument();
        const MaterialDocument& getDocument() const;

        std::function<void()> onSaveRequested;

    protected:
        void onDraw(ui::Canvas& canvas) override;

    private:
        struct PanelSwitch
        {
            ui::DockPanel* panel{nullptr};
            ui::Checkbox* box{nullptr};
        };

        void addHeader();
        void addPanels(const PreviewDesc& desc);
        void addPanelSwitch(ui::DockPanel& panel, std::string tooltip);
        void showDocument();
        void showChanges();
        void showPanelSwitches();

        engine::assets::AssetDatabase& m_database;
        TexturePictures m_pictures;
        MaterialDocument m_document;
        std::optional<uint64_t> m_shownRevision;
        engine::assets::MaterialFile m_previewed;

        ui::Widget* m_header{nullptr};
        ui::Button* m_save{nullptr};
        ui::Label* m_path{nullptr};
        ui::Widget* m_error{nullptr};
        ui::DockArea* m_dock{nullptr};
        ui::DockPanel* m_previewPanel{nullptr};
        PreviewView* m_preview{nullptr};
        MaterialNodes* m_nodes{nullptr};
        MaterialValues* m_values{nullptr};
        std::vector<PanelSwitch> m_switches;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_VIEW_HPP
