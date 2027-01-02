#ifndef VLX_EDITOR_NEW_MATERIAL_DIALOG_HPP
#define VLX_EDITOR_NEW_MATERIAL_DIALOG_HPP

#include "engine/assets/asset_database.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/text_field.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace vlx::editor
{
    class NewMaterialDialog : public ui::Dialog
    {
    public:
        explicit NewMaterialDialog(engine::assets::AssetDatabase& database);

        void show(const std::filesystem::path& folder);
        void showForChild(const std::filesystem::path& parent);

        std::function<void(const std::filesystem::path&)> onCreated;

    private:
        void start(const std::string& name);
        void checkName();
        void create();
        void warn(std::string text);

        engine::assets::AssetDatabase& m_database;
        std::filesystem::path m_folder;
        std::filesystem::path m_parentMaterial;
        std::optional<std::filesystem::path> m_file;
        ui::TextField* m_name{nullptr};
        ui::Label* m_note{nullptr};
        ui::Button* m_create{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_NEW_MATERIAL_DIALOG_HPP
