#ifndef VLX_EDITOR_SHADER_VALUES_HPP
#define VLX_EDITOR_SHADER_VALUES_HPP

#include "asset_pictures.hpp"
#include "material_document.hpp"
#include "property_list.hpp"
#include "texture_field.hpp"
#include "texture_pictures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/shader_graph.hpp"

#include "vellumix/ui/widget.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace vlx::editor
{
    class ShaderValues : public ui::Widget
    {
    public:
        ShaderValues(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures);

        void show(uint32_t node);
        void update();
        void updatePicker();

    private:
        void showTexture();
        void showColor();
        void showNumber();
        void showInputs(std::string_view text);

        PropertyList& addList(std::string title);
        void addName();
        engine::assets::ShaderNode getNode() const;
        float getInputNumber(uint32_t pin) const;
        bool isJoined(uint32_t pin) const;
        void change(std::string_view label, const std::function<void(engine::assets::ShaderNode&)>& edit);

        MaterialDocument& m_document;
        engine::assets::AssetDatabase& m_database;
        const TexturePictures& m_pictures;
        AssetPictures& m_assetPictures;

        uint32_t m_node{engine::assets::ShaderGraph::k_surface};
        ui::Widget* m_area{nullptr};
        ui::Widget* m_content{nullptr};
        PropertyList* m_list{nullptr};
        TextureField* m_texture{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SHADER_VALUES_HPP
