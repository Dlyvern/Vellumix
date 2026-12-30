#ifndef VLX_EDITOR_MATERIAL_NODES_HPP
#define VLX_EDITOR_MATERIAL_NODES_HPP

#include "asset_pictures.hpp"
#include "material_document.hpp"
#include "material_graph.hpp"
#include "texture_picker.hpp"
#include "texture_pictures.hpp"

#include "engine/assets/asset_database.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/action.hpp"
#include "vellumix/ui/drag_data.hpp"
#include "vellumix/ui/menu.hpp"
#include "vellumix/ui/node_view.hpp"
#include "vellumix/ui/widget.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace vlx::editor
{
    class MaterialNodes : public ui::Widget
    {
    public:
        MaterialNodes(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures);

        void reset();
        void update();
        void updatePicker();
        void showAll();
        void focus();

        MaterialNode getSelected() const;

        std::function<void()> onSelected;

    private:
        struct Box
        {
            ui::NodeBox* box{nullptr};
            std::vector<ui::NodePin*> inputs;
            std::vector<ui::NodePin*> outputs;
        };

        struct TextureItem
        {
            MaterialNode node{MaterialNode::Surface};
            ui::MenuItem* item{nullptr};
        };

        void addMenu();
        void addDropMenu();
        void addTextureItems(ui::Menu& menu, const std::function<void(MaterialNode)>& onChosen);
        void addColor();
        void chooseTexture(MaterialNode node, math::Vec2 position);
        void setTexture(MaterialNode node, const std::filesystem::path& file);
        bool canDrop(const ui::DragData& data, const ui::NodeBox* box) const;
        void drop(const std::filesystem::path& file, const ui::NodeBox* box, math::Vec2 position);
        void addDropped(MaterialNode node);
        std::optional<MaterialNode> findNode(const ui::NodeBox* box) const;
        void updateActions();
        void select(MaterialNode node);
        void showNew(MaterialNode node);
        void reportSelection();
        void removeMissing(const MaterialGraph& graph);
        void showNode(const MaterialGraph& graph, const MaterialGraph::Node& node);
        void showInput(ui::NodePin& shown, const MaterialGraph::Pin& pin, bool isJoined);
        void showPicture(MaterialNode node);
        void showWires(const MaterialGraph& graph);

        void arrange();
        void place(MaterialNode node);
        void placeAt(ui::NodeBox& box, math::Vec2 place);
        void placeMultiply();
        void placeInColumn(ui::NodeBox& box);
        bool isFree(const ui::NodeBox& box) const;
        bool overlaps(const ui::NodeBox& a, const ui::NodeBox& b) const;
        std::string getTitle(MaterialNode node) const;

        MaterialDocument& m_document;
        engine::assets::AssetDatabase& m_database;
        const TexturePictures& m_pictures;

        ui::NodeView* m_view{nullptr};
        std::unordered_map<MaterialNode, Box> m_boxes;
        std::unordered_map<MaterialNode, math::Vec2> m_places;
        MaterialNode m_selected{MaterialNode::Surface};

        ui::Menu* m_menu{nullptr};
        math::Vec2 m_menuPosition{0.0f};
        std::vector<TextureItem> m_textureItems;
        TexturePicker* m_picker{nullptr};
        MaterialNode m_pickedNode{MaterialNode::Surface};

        ui::Menu* m_dropMenu{nullptr};
        std::filesystem::path m_droppedFile;
        math::Vec2 m_dropPlace{0.0f};
        std::optional<MaterialNode> m_droppedNode;

        ui::Action* m_addColor{nullptr};
        ui::Action* m_remove{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_NODES_HPP
