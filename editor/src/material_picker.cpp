#include "material_picker.hpp"

#include "icons.hpp"

#include "engine/assets/material_file.hpp"

namespace vlx::editor
{
    static constexpr float k_width = 340.0f;

    MaterialPicker::MaterialPicker(const engine::assets::AssetDatabase& database, AssetPictures& pictures) : FilePicker(database, pictures, {"Search materials...", "No material files yet", icons::drawMaterial, false, k_width})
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
