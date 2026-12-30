#ifndef VLX_EDITOR_TEXTURE_FIELD_HPP
#define VLX_EDITOR_TEXTURE_FIELD_HPP

#include "asset_pictures.hpp"
#include "property_list.hpp"
#include "texture_picker.hpp"
#include "texture_pictures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_reference.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/widget.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace vlx::editor
{
    class TextureField : public ui::Widget
    {
    public:
        TextureField(const engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures, float nameWidth);

        void update();
        void updatePicker();
        PropertyList& getProperties();

        std::function<std::optional<engine::assets::AssetReference>()> getTexture;
        std::function<void(const std::filesystem::path&)> onPicked;

    private:
        class Picture;

        ui::Label& addLabel(std::string name);
        void choose();
        void show(const engine::assets::AssetReference& texture);

        const engine::assets::AssetDatabase& m_database;
        const TexturePictures& m_pictures;

        Picture* m_picture{nullptr};
        ui::Button* m_choice{nullptr};
        TexturePicker* m_picker{nullptr};
        PropertyList* m_properties{nullptr};
        ui::Label* m_size{nullptr};
        ui::Label* m_folder{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_TEXTURE_FIELD_HPP
