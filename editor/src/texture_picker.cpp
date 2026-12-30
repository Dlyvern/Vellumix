#include "texture_picker.hpp"

#include "icons.hpp"

namespace vlx::editor
{
    static constexpr float k_width = 464.0f;

    TexturePicker::TexturePicker(const engine::assets::AssetDatabase& database, AssetPictures& pictures) : FilePicker(database, pictures, {"Search textures...", "No textures in this project yet", icons::drawTexture, true, k_width})
    {

    }

    std::vector<std::filesystem::path> TexturePicker::findFiles(const engine::assets::AssetDatabase& database) const
    {
        std::vector<std::filesystem::path> files;
        database.eachTexture([&files](const std::filesystem::path& path) { files.push_back(path); });
        return files;
    }
} //namespace vlx::editor
