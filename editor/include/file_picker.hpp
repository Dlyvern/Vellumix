#ifndef VLX_EDITOR_FILE_PICKER_HPP
#define VLX_EDITOR_FILE_PICKER_HPP

#include "asset_pictures.hpp"
#include "list_picker.hpp"
#include "shown_pictures.hpp"

#include "engine/assets/asset_database.hpp"

#include "vellumix/ui/icon_function.hpp"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vlx::editor
{
    class FilePicker : public ListPicker
    {
    public:
        void setFile(std::optional<std::filesystem::path> file);
        void update();

        std::function<void(const std::filesystem::path&)> onPicked;

    protected:
        struct Look
        {
            std::string searchText;
            std::string emptyText;
            ui::IconFunction icon{nullptr};
            bool showsExtension{false};
            float width{k_defaultWidth};
        };

        FilePicker(const engine::assets::AssetDatabase& database, AssetPictures& pictures, Look look);

        virtual std::vector<std::filesystem::path> findFiles(const engine::assets::AssetDatabase& database) const = 0;

        void fill() override;
        void pick(size_t index) override;

    private:
        const engine::assets::AssetDatabase& m_database;
        AssetPictures& m_pictures;
        const Look m_look;
        std::optional<std::filesystem::path> m_file;
        std::vector<std::filesystem::path> m_files;
        ShownPictures m_shown;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_FILE_PICKER_HPP
