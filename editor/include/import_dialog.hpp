#ifndef VLX_EDITOR_IMPORT_DIALOG_HPP
#define VLX_EDITOR_IMPORT_DIALOG_HPP

#include "model_box.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/model_import.hpp"
#include "engine/model_importer.hpp"
#include "engine/model_loader.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/checkbox.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/progress_bar.hpp"
#include "vellumix/ui/slider.hpp"
#include "vellumix/ui/tab_bar.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/tree_view.hpp"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class ImportDialog : public ui::Dialog
    {
    public:
        using ImportedCallback = std::function<void(const std::filesystem::path&)>;

        ImportDialog(engine::ModelLoader& models, engine::assets::AssetDatabase& database);

        void show(const std::filesystem::path& model);
        void importModel(const std::filesystem::path& model, const std::filesystem::path& folder, ImportedCallback onImported);
        void update();

        static bool needsImport(const std::filesystem::path& model);

    private:
        void addSummary(ui::Widget& parent);
        void addMissingTextures(ui::Widget& parent);
        void addLists(ui::Widget& parent);
        void addProgress(ui::Widget& parent);
        void addMaterialImport(ui::Widget& parent);
        void addMeshOptions(ui::Widget& parent);
        static ui::Widget& addRow(ui::Widget& parent, std::string_view name);

        void showImporter();
        void showProgress(bool visible);
        std::string getImporterText() const;
        void finishImport();
        void stopImport();

        void showImport();
        void showSummary();
        void showMissingTextures();
        void showMaterialImport();
        void showList();
        void showNames();
        void showMeshOptions();

        bool showsMaterials() const;
        bool canImportMaterials() const;
        std::vector<engine::assets::MeshSettings> getSelectedMeshes() const;
        static std::string getMaterialText(const engine::ModelImport::MaterialGuess& material);
        std::string getMeshText(const std::string& mesh) const;

        void changeDetail(size_t choice);
        void changeSway(float sway);
        void apply();

        engine::ModelLoader& m_models;
        engine::assets::AssetDatabase& m_database;
        std::filesystem::path m_path;
        engine::ModelImport m_import;

        std::unique_ptr<engine::ModelImporter> m_importer;
        std::vector<std::unique_ptr<engine::ModelImporter>> m_cancelledImporters;
        std::filesystem::path m_folder;
        ImportedCallback m_onImported;

        ui::Widget* m_progressArea{nullptr};
        ui::Label* m_step{nullptr};
        ui::ProgressBar* m_progress{nullptr};

        ui::Widget* m_summary{nullptr};
        ModelBox* m_box{nullptr};
        ui::Label* m_size{nullptr};
        ui::Label* m_counts{nullptr};
        ui::Widget* m_packingArea{nullptr};
        ui::ComboBox* m_packing{nullptr};
        ui::Widget* m_missingArea{nullptr};
        ui::Label* m_missingCount{nullptr};
        ui::TreeView* m_missingList{nullptr};

        ui::Widget* m_lists{nullptr};
        ui::TabBar* m_tabs{nullptr};
        ui::Widget* m_materialImport{nullptr};
        ui::Checkbox* m_importsMaterials{nullptr};
        ui::TextField* m_materialFolder{nullptr};
        ui::TextField* m_search{nullptr};
        ui::TreeView* m_list{nullptr};
        ui::Label* m_materialNote{nullptr};

        ui::Widget* m_meshOptions{nullptr};
        ui::ComboBox* m_detail{nullptr};
        ui::Slider* m_sway{nullptr};
        ui::Label* m_swayValue{nullptr};

        ui::Button* m_apply{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_IMPORT_DIALOG_HPP
