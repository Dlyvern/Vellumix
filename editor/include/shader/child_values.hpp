#ifndef VLX_EDITOR_CHILD_VALUES_HPP
#define VLX_EDITOR_CHILD_VALUES_HPP

#include "asset_pictures.hpp"
#include "material_document.hpp"
#include "property_list.hpp"
#include "texture_picker.hpp"
#include "texture_pictures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/shader_graph.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/image.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace vlx::editor
{
    class ChildValues : public ui::Widget
    {
    public:
        ChildValues(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures);

        void update();
        void updatePickers();

    protected:
        bool acceptsFocus() const override;
        bool acceptsTabFocus() const override;

    private:
        struct Box
        {
            uint32_t id{0};
            std::string name;
            engine::assets::ShaderNodeType type{engine::assets::ShaderNodeType::Surface};

            bool operator==(const Box&) const = default;
        };

        std::vector<Box> findBoxes() const;
        engine::assets::ShaderNode getNode(uint32_t box) const;
        NumberLimits findLimits(uint32_t box) const;

        void addRows();
        PropertyRow& addRow(const Box& box);
        PropertyRow& addTexture(const Box& box);
        void showTexture(uint32_t box, ui::Image& picture, ui::Button& choice) const;
        void showHint();

        MaterialDocument& m_document;
        engine::assets::AssetDatabase& m_database;
        const TexturePictures& m_pictures;
        AssetPictures& m_assetPictures;

        std::vector<Box> m_boxes;
        std::vector<TexturePicker*> m_pickers;
        ui::Widget* m_area{nullptr};
        ui::Label* m_hint{nullptr};
        ui::Label* m_help{nullptr};
        PropertyList* m_list{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_CHILD_VALUES_HPP
