#ifndef VLX_EDITOR_MATERIAL_VALUES_HPP
#define VLX_EDITOR_MATERIAL_VALUES_HPP

#include "material_document.hpp"
#include "material_graph.hpp"
#include "property_list.hpp"
#include "texture_pictures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/section.hpp"
#include "vellumix/ui/widget.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class MaterialValues : public ui::Widget
    {
    public:
        MaterialValues(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures);

        void reset();
        void show(MaterialNode node);
        void update();

    private:
        class Picture;

        struct Glow
        {
            math::Vec3 color{1.0f};
            float strength{0.0f};
        };

        template<typename T>
        using Member = T engine::assets::MaterialFile::*;

        void showSurface();
        void showColor();
        void showTexture(MaterialNode node);
        void showMultiply();

        std::optional<std::filesystem::path> findFile(MaterialNode node) const;
        bool hasSource(MaterialNode ownTexture) const;

        PropertyList& addSection(std::string title);
        PropertyList& addList(ui::Section& section);
        PropertyRow& addShare(PropertyList& list, std::string name, Member<float> member, std::string suffix = {});
        void addTexturedShare(PropertyList& list, std::string name, Member<float> member, MaterialNode ownTexture, const std::string& text);
        static ui::Label& addText(PropertyList& list, std::string name, std::string text);

        template<typename T>
        void change(std::string_view label, Member<T> member, const T& value);
        void changeGlow(const Glow& glow);
        void splitGlow();

        MaterialDocument& m_document;
        engine::assets::AssetDatabase& m_database;
        const TexturePictures& m_pictures;

        ui::Widget* m_area{nullptr};
        ui::Widget* m_content{nullptr};
        std::vector<PropertyList*> m_lists;
        Glow m_glow;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_VALUES_HPP
