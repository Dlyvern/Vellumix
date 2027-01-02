#ifndef VLX_EDITOR_SHADER_NODES_HPP
#define VLX_EDITOR_SHADER_NODES_HPP

#include "asset_pictures.hpp"
#include "material_document.hpp"
#include "texture_picker.hpp"
#include "texture_pictures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/action.hpp"
#include "vellumix/ui/color.hpp"
#include "vellumix/ui/drag_data.hpp"
#include "vellumix/ui/menu.hpp"
#include "vellumix/ui/node_view.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vlx::editor
{
    class ShaderNodes : public ui::Widget
    {
    public:
        ShaderNodes(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures);

        void reset();
        void update();
        void updatePicker();
        void showAll();
        void focus();
        void setFailed(std::optional<uint32_t> node);

        uint32_t getSelected() const;

        std::function<void()> onSelected;

    private:
        struct Box
        {
            engine::assets::ShaderNodeType type{engine::assets::ShaderNodeType::Surface};
            ui::NodeBox* box{nullptr};
            std::vector<ui::NodePin*> inputs;
            std::vector<ui::NodePin*> outputs;
        };

        void addMenu();
        void addNode(engine::assets::ShaderNode node, math::Vec2 place);
        void addTexture(const std::filesystem::path& file, math::Vec2 place);
        void setTexture(uint32_t node, const std::filesystem::path& file);
        void pickTexture(std::optional<uint32_t> node, math::Vec2 position);
        void removeSelected();
        void renameSelected();
        void moveLine(const ui::WireMove& move);
        void changeNumber(const engine::assets::ShaderEnd& pin, float number);
        void changeGraph(std::string_view label, engine::assets::ShaderGraph graph);

        bool canRename(uint32_t node) const;
        bool canDrop(const ui::DragData& data, const ui::NodeBox* box) const;
        void drop(const std::filesystem::path& file, const ui::NodeBox* box, math::Vec2 position);

        void select(uint32_t node);
        void reportSelection();
        void updateActions();
        void removeMissing(const engine::assets::ShaderGraph& graph);
        void showNode(const engine::assets::ShaderNode& node);
        void showPins(const engine::assets::ShaderGraph& graph, const engine::assets::ShaderNode& node, engine::assets::ShaderValueType result);
        void showLines(const engine::assets::ShaderGraph& graph);

        const engine::assets::ShaderGraph* getGraph() const;
        std::optional<uint32_t> findNode(const ui::NodeBox* box) const;
        std::optional<engine::assets::ShaderEnd> findEnd(const ui::NodePin* pin) const;
        std::string findProblem(const ui::NodePin& output, const ui::NodePin& input) const;
        std::string getTitle(const engine::assets::ShaderNode& node) const;
        std::optional<ui::NodeNumber> findNumber(const engine::assets::ShaderNode& node, uint32_t pin) const;
        ui::Color getColor(engine::assets::ShaderValueType type) const;

        MaterialDocument& m_document;
        engine::assets::AssetDatabase& m_database;
        const TexturePictures& m_pictures;

        ui::NodeView* m_view{nullptr};
        std::unordered_map<uint32_t, Box> m_boxes;
        uint32_t m_selected{engine::assets::ShaderGraph::k_surface};
        std::optional<uint32_t> m_failed;

        ui::Menu* m_menu{nullptr};
        math::Vec2 m_menuPosition{0.0f};
        ui::Action* m_rename{nullptr};
        ui::Action* m_remove{nullptr};

        TexturePicker* m_picker{nullptr};
        std::optional<uint32_t> m_pickedNode;
        math::Vec2 m_pickedPlace{0.0f};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SHADER_NODES_HPP
