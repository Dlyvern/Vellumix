#ifndef VLX_EDITOR_IMPORT_DIALOG_HPP
#define VLX_EDITOR_IMPORT_DIALOG_HPP

#include "model_box.hpp"

#include "engine/model_loader.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/checkbox.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/tab_bar.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/tree_view.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class ImportDialog : public ui::Dialog
    {
    public:
        explicit ImportDialog(engine::ModelLoader& models);

        void show(const std::filesystem::path& model);

    private:
        using MaterialGuess = engine::ModelImport::MaterialGuess;

        void addSummary(ui::Widget& parent);
        void addLists(ui::Widget& parent);
        void addMaterialOptions(ui::Widget& parent);
        void addMeshOptions(ui::Widget& parent);
        static ui::Widget& addRow(ui::Widget& parent, std::string_view name);

        void showSummary();
        void showList();
        void showNames();
        void showOptions();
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
        void changeDetail(size_t choice);
        void apply();

        engine::ModelLoader& m_models;
        std::filesystem::path m_path;
        engine::ModelImport m_import;

        ModelBox* m_box{nullptr};
        ui::Label* m_size{nullptr};
        ui::Label* m_counts{nullptr};
        ui::Widget* m_packingArea{nullptr};
        ui::ComboBox* m_packing{nullptr};

        ui::TabBar* m_tabs{nullptr};
        ui::TextField* m_search{nullptr};
        ui::TreeView* m_list{nullptr};

        ui::Widget* m_materialOptions{nullptr};
        ui::ComboBox* m_surface{nullptr};
        ui::Checkbox* m_doubleSided{nullptr};
        ui::Widget* m_textureOptions{nullptr};
        ui::ComboBox* m_compression{nullptr};
        ui::Widget* m_meshOptions{nullptr};
        ui::ComboBox* m_detail{nullptr};

        ui::Button* m_apply{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_IMPORT_DIALOG_HPP
