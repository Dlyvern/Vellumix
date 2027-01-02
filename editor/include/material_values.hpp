#ifndef VLX_EDITOR_MATERIAL_VALUES_HPP
#define VLX_EDITOR_MATERIAL_VALUES_HPP

#include "asset_pictures.hpp"
#include "material_document.hpp"
#include "material_graph.hpp"
#include "property_list.hpp"
#include "texture_field.hpp"
#include "texture_pictures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"

#include "vellumix/ui/widget.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class MaterialValues : public ui::Widget
    {
    public:
        MaterialValues(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures);

        void show(MaterialNode node);
        void update();
        void updatePicker();

    private:
        template<typename T>
        using Member = T engine::assets::MaterialFile::*;

        void showSurface();
        void showColor();
        void showTexture(MaterialNode node);
        void showMultiply();

        bool hasSource(MaterialNode ownTexture) const;
        bool hasTexture() const;
        bool isCustom() const;
        bool isJoined(engine::assets::SurfaceInput input) const;

        PropertyList& addSection(std::string title);
        PropertyRow& addColor(PropertyList& list, std::string name);
        PropertyRow& addShare(PropertyList& list, std::string name, Member<float> member, std::string suffix = {});
        PropertyRow& addDecalChange(PropertyList& list, std::string name, bool engine::assets::DecalChanges::* part);
        void addTexturedShare(PropertyList& list, std::string name, Member<float> member, MaterialNode ownTexture, engine::assets::SurfaceInput input, const std::string& text);

        template<typename T>
        void change(std::string_view label, Member<T> member, const T& value);

        MaterialDocument& m_document;
        engine::assets::AssetDatabase& m_database;
        const TexturePictures& m_pictures;
        AssetPictures& m_assetPictures;

        ui::Widget* m_area{nullptr};
        ui::Widget* m_content{nullptr};
        TextureField* m_texture{nullptr};
        std::vector<PropertyList*> m_lists;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_VALUES_HPP
