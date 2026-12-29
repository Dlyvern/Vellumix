#ifndef VLX_EDITOR_FILE_PICKER_HPP
#define VLX_EDITOR_FILE_PICKER_HPP

#include "list_picker.hpp"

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

        FilePicker(const engine::assets::AssetDatabase& database, Look look);

        virtual std::vector<std::filesystem::path> findFiles(const engine::assets::AssetDatabase& database) const = 0;

        void fill() override;
        void pick(size_t index) override;

    private:
        const engine::assets::AssetDatabase& m_database;
        const Look m_look;
        std::optional<std::filesystem::path> m_file;
        std::vector<std::filesystem::path> m_files;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_FILE_PICKER_HPP
