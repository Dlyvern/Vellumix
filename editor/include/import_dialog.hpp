#ifndef VLX_EDITOR_IMPORT_DIALOG_HPP
#define VLX_EDITOR_IMPORT_DIALOG_HPP

#include "model_box.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/model_importer.hpp"
#include "engine/model_loader.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/checkbox.hpp"
#include "vellumix/ui/color_picker.hpp"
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
#include <optional>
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
        using MaterialGuess = engine::ModelImport::MaterialGuess;

        struct SliderRow
        {
            ui::Widget* row{nullptr};
            ui::Slider* slider{nullptr};
            ui::Label* value{nullptr};
        };

        void addSummary(ui::Widget& parent);
        void addMissingTextures(ui::Widget& parent);
        void addLists(ui::Widget& parent);
        void addProgress(ui::Widget& parent);
        void addMaterialOptions(ui::Widget& parent);
        void addMeshOptions(ui::Widget& parent);
        static ui::Widget& addRow(ui::Widget& parent, std::string_view name);
        static SliderRow addSliderRow(ui::Widget& parent, std::string_view name, const std::string& tooltip);

        void showImporter();
        void showProgress(bool visible);
        std::string getImporterText() const;
        void finishImport();
        void stopImport();

        void showImport();
        void showSummary();
        void showMissingTextures();
        void showList();
        void showNames();
        void showOptions();
        void showMaterialSliders(const std::vector<size_t>& selection);
        void showSway(const std::vector<size_t>& selection);
        template<typename GetValue>
        static void showSlider(const SliderRow& row, const std::vector<size_t>& selection, const GetValue& getValue);
        static void showChoice(ui::ComboBox& box, std::vector<std::string> choices, std::optional<size_t> selected);

        bool showsMaterials() const;
        std::vector<size_t> getSelection() const;
        std::string getMaterialText(const MaterialGuess& material) const;
        std::string getMeshText(const std::string& mesh) const;

        engine::assets::AlphaMode getSurface(const MaterialGuess& material) const;
        bool isDoubleSided(const MaterialGuess& material) const;
        bool isCompressed(const MaterialGuess& material) const;
        void setSurface(const MaterialGuess& material, engine::assets::AlphaMode surface);
        void setDoubleSided(const MaterialGuess& material, bool doubleSided);

        void changeSurface(size_t choice);
        void changeSides(bool doubleSided);
        void changeCompression(size_t choice);
        void changeMaterials(float engine::assets::MaterialSettings::* setting, float value);
        void changeSubsurfaceColor(ui::Color color);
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
        ui::TextField* m_search{nullptr};
        ui::TreeView* m_list{nullptr};

        ui::Widget* m_materialOptions{nullptr};
        ui::ComboBox* m_surface{nullptr};
        ui::Checkbox* m_doubleSided{nullptr};
        ui::Widget* m_textureOptions{nullptr};
        ui::ComboBox* m_compression{nullptr};
        SliderRow m_subsurface;
        ui::Widget* m_subsurfaceColorOptions{nullptr};
        ui::ColorPicker* m_subsurfaceColor{nullptr};
        SliderRow m_flutter;
        ui::Widget* m_meshOptions{nullptr};
        ui::ComboBox* m_detail{nullptr};
        SliderRow m_sway;

        ui::Button* m_apply{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_IMPORT_DIALOG_HPP
