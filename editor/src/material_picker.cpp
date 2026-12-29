#include "material_picker.hpp"

#include "icons.hpp"

#include "engine/assets/material_file.hpp"

namespace vlx::editor
{
    MaterialPicker::MaterialPicker(const engine::assets::AssetDatabase& database) : FilePicker(database, {"Search materials...", "No material files yet", icons::drawMaterial})
    {

    }

    std::vector<std::filesystem::path> MaterialPicker::findFiles(const engine::assets::AssetDatabase& database) const
    {
        std::vector<std::filesystem::path> files;

        database.eachAsset([&files](engine::assets::AssetId, const std::filesystem::path& path)
        {
            if(path.extension() == engine::assets::k_materialExtension)
                files.push_back(path);
        });

        return files;
    }
} //namespace vlx::editor
