#include "material_nodes.hpp"

#include "asset_folders.hpp"
#include "linear_color.hpp"
#include "surface_numbers.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/platform/input.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string_view>

namespace vlx::editor
{
    using engine::assets::ShaderNodeKind;
    using engine::assets::ShaderNodeType;
    using engine::assets::ShaderPin;
    using engine::assets::SurfaceInput;

    static constexpr float k_boxWidth = 190.0f;
    static constexpr float k_smallWidth = 130.0f;
    static constexpr float k_columnGap = 46.0f;
    static constexpr float k_rowGap = 10.0f;

    static std::optional<SurfaceInput> findSurfaceInput(std::string_view name)
    {
        const std::span<const ShaderPin> inputs = ShaderNodeKind::get(ShaderNodeType::Surface).inputs;
        const auto found = std::ranges::find(inputs, name, &ShaderPin::name);
        return found == inputs.end() ? std::nullopt : std::optional(static_cast<SurfaceInput>(found - inputs.begin()));
    }

    MaterialNodes::MaterialNodes(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures) : m_document(document), m_database(database), m_pictures(pictures)
    {
        setLayout({ui::Direction::Column});

        m_view = &add<ui::NodeView>();
        m_view->setStretch(1.0f);
        m_view->onSelected = [this](const ui::NodeBox* box)
        {
            m_selected = findNode(box).value_or(MaterialNode::Surface);
            reportSelection();
        };

        m_view->onPictureClicked = [this](const ui::NodeBox&, math::Vec2 position) { chooseTexture(m_selected, position); };
        m_view->onNumberChanged = [this](const ui::NodePin& pin, float number)
        {
            if(const std::optional<SurfaceInput> input = findSurfaceInput(pin.getName()))
                changeSurfaceNumber(m_document, *input, number);
        };

        m_view->onColorChanged = [this](const ui::NodeBox&, ui::Color color)
        {
            engine::assets::MaterialFile material = m_document.getMaterial();
            material.color = math::Vec4(toLinear(color), material.color.a);
            m_document.change("Change Color", material);
        };

        m_view->canDrop = [this](const ui::DragData& data, const ui::NodeBox* box) { return canDrop(data, box); };
        m_view->onDropped = [this](const ui::DragData& data, const ui::NodeBox* box, math::Vec2 position) { drop(data.get<AssetFolders::Item>()->path, box, position); };

        m_picker = &m_view->add<TexturePicker>(m_database, assetPictures);
        m_picker->onPicked = [this](const std::filesystem::path& file) { setTexture(m_pickedNode, file); };
        m_picker->onClosed = [this] { focus(); };

        addMenu();
        addDropMenu();
    }

    void MaterialNodes::addMenu()
    {
        m_addColor = &addAction("Add Color");
        m_addColor->onTriggered = [this] { addColor(); };

        m_remove = &addAction("Remove", {platform::Key::Delete});
        m_remove->onTriggered = [this] { m_document.remove(m_selected); };

        m_menu = &m_view->add<ui::Menu>();
        addTextureItems(m_menu->addMenu("Add Texture"), [this](MaterialNode node) { chooseTexture(node, m_menuPosition); });
        m_menu->addItem(*m_addColor);
        m_menu->addItem(*m_remove);
        m_menu->addSeparator();
        m_menu->addItem("Show All Nodes", "Home").onClicked = [this] { showAll(); };

        m_view->onMenuRequested = [this](const ui::NodeBox*, math::Vec2 position)
        {
            m_menuPosition = position;
            m_menu->openAt(position);
        };
    }

    void MaterialNodes::addDropMenu()
    {
        m_dropMenu = &m_view->add<ui::Menu>();
        m_dropMenu->addItem("Use this texture as").setEnabled(false);
        m_dropMenu->addSeparator();
        addTextureItems(*m_dropMenu, [this](MaterialNode node) { addDropped(node); });
    }

    void MaterialNodes::addTextureItems(ui::Menu& menu, const std::function<void(MaterialNode)>& onChosen)
    {
        const auto addTexture = [&](MaterialNode node, std::string text, std::string tooltip)
        {
            ui::MenuItem& item = menu.addItem(std::move(text));
            item.setTooltip(std::move(tooltip));
            item.onClicked = [onChosen, node] { onChosen(node); };
            m_textureItems.push_back({node, &item});
        };

        addTexture(MaterialNode::BaseColorTexture, "Base color", "The colors of the surface");
        addTexture(MaterialNode::NormalTexture, "Normal", "Small bumps and scratches. These textures look blue and purple.");
        addTexture(MaterialNode::RoughnessTexture, "Roughness", "Black = a mirror, white = completely matt");
        addTexture(MaterialNode::MetallicTexture, "Metallic", "White = metal, black = no metal");
        addTexture(MaterialNode::OcclusionTexture, "Occlusion", "Dark where little light gets in, for example in cracks");
        addTexture(MaterialNode::GlowTexture, "Glow", "The places that send out light");
        menu.addSeparator();
        addTexture(MaterialNode::PackedTexture, "Occlusion, roughness and metallic in one", "One texture that holds all three: red = occlusion, green = roughness, blue = metallic.\nIts name often ends with ORM or ARM.");
    }

    void MaterialNodes::reset()
    {
        for(const auto& [node, box] : m_boxes)
            m_view->removeBox(*box.box);

        m_boxes.clear();
        m_places.clear();
        update();
        arrange();
        showAll();
        select(MaterialNode::Surface);
    }

    void MaterialNodes::update()
    {
        const MaterialGraph graph = m_document.getGraph();
        removeMissing(graph);

        for(const MaterialGraph::Node& node : graph.nodes)
            showNode(graph, node);

        showWires(graph);
        updateActions();
    }

    void MaterialNodes::updatePicker()
    {
        m_picker->update();
    }

    void MaterialNodes::updateActions()
    {
        m_addColor->setEnabled(!m_document.hasColorNode());
        m_remove->setEnabled(m_document.canRemove(m_selected));

        for(const TextureItem& texture : m_textureItems)
            texture.item->setEnabled(!MaterialGraph::findTexture(m_document.getMaterial(), texture.node));
    }

    void MaterialNodes::showAll()
    {
        m_view->showAll();
    }

    void MaterialNodes::addColor()
    {
        m_document.addColorNode();
        update();
        showNew(MaterialNode::Color);
    }

    void MaterialNodes::chooseTexture(MaterialNode node, math::Vec2 position)
    {
        const std::optional<engine::assets::AssetReference> texture = MaterialGraph::findTexture(m_document.getMaterial(), node);

        m_pickedNode = node;
        m_picker->setFile(texture ? m_database.findPath(*texture) : std::nullopt);
        m_picker->openAt(position);
    }

    void MaterialNodes::setTexture(MaterialNode node, const std::filesystem::path& file)
    {
        const bool isNew = !m_boxes.contains(node);
        m_document.setTexture(node, m_database.makeTextureReference(file));
        update();

        if(isNew)
            showNew(node);
    }

    bool MaterialNodes::canDrop(const ui::DragData& data, const ui::NodeBox* box) const
    {
        const AssetFolders::Item* item = data.get<AssetFolders::Item>();

        if(!item || item->type != AssetFolders::ItemType::Texture)
            return false;

        if(const std::optional<MaterialNode> node = findNode(box))
            return MaterialGraph::findTextureMember(*node) != nullptr;

        return std::ranges::any_of(k_textureNodes, [this](MaterialNode node) { return !m_boxes.contains(node); });
    }

    void MaterialNodes::drop(const std::filesystem::path& file, const ui::NodeBox* box, math::Vec2 position)
    {
        if(const std::optional<MaterialNode> node = findNode(box))
        {
            select(*node);
            setTexture(*node, file);
            return;
        }

        m_droppedFile = file;
        m_dropPlace = m_view->toPlace(position);
        m_dropMenu->openAt(position);
    }

    void MaterialNodes::addDropped(MaterialNode node)
    {
        m_droppedNode = node;
        setTexture(node, m_droppedFile);
        m_droppedNode.reset();
    }

    std::optional<MaterialNode> MaterialNodes::findNode(const ui::NodeBox* box) const
    {
        const auto found = std::ranges::find_if(m_boxes, [box](const auto& entry) { return entry.second.box == box; });
        return found == m_boxes.end() ? std::nullopt : std::optional(found->first);
    }

    void MaterialNodes::focus()
    {
        m_view->requestFocus();
    }

    MaterialNode MaterialNodes::getSelected() const
    {
        return m_selected;
    }

    void MaterialNodes::select(MaterialNode node)
    {
        m_selected = node;
        m_view->setSelected(m_boxes.at(node).box);
        reportSelection();
    }

    void MaterialNodes::showNew(MaterialNode node)
    {
        const auto box = m_boxes.find(node);

        if(box == m_boxes.end())
            return;

        select(node);
        m_view->scrollTo(*box->second.box);
    }

    void MaterialNodes::reportSelection()
    {
        updateActions();

        if(onSelected)
            onSelected();
    }

    void MaterialNodes::removeMissing(const MaterialGraph& graph)
    {
        std::erase_if(m_boxes, [&](const auto& entry)
        {
            if(graph.find(entry.first))
                return false;

            m_places[entry.first] = entry.second.box->getPosition();
            m_view->removeBox(*entry.second.box);
            return true;
        });

        if(!m_boxes.empty() && !m_boxes.contains(m_selected))
            select(MaterialNode::Surface);
    }

    void MaterialNodes::showNode(const MaterialGraph& graph, const MaterialGraph::Node& node)
    {
        const bool isNew = !m_boxes.contains(node.kind);
        Box& box = m_boxes[node.kind];

        if(isNew)
        {
            box.box = &m_view->addBox("");
            box.box->setWidth(node.kind == MaterialNode::Color || node.kind == MaterialNode::Multiply ? k_smallWidth : k_boxWidth);

            for(const MaterialGraph::Pin& pin : node.inputs)
                box.inputs.push_back(&box.box->addInput(pin.name));

            for(const MaterialGraph::Pin& pin : node.outputs)
                box.outputs.push_back(&box.box->addOutput(pin.name));
        }

        for(size_t index = 0; index < node.inputs.size(); ++index)
            showInput(*box.inputs[index], node.inputs[index], graph.isJoined(node.kind, node.inputs[index].name));

        box.box->setTitle(getTitle(node.kind));
        showPicture(node.kind);

        if(node.kind == MaterialNode::Color)
            box.box->setColor(toSrgb(math::Vec3(m_document.getMaterial().color)));

        if(isNew)
            place(node.kind);
    }

    void MaterialNodes::showInput(ui::NodePin& shown, const MaterialGraph::Pin& pin, bool isJoined)
    {
        const std::optional<SurfaceInput> input = pin.value.empty() ? std::nullopt : findSurfaceInput(pin.name);
        std::optional<ui::NodeNumber> number = input ? findSurfaceNumber(m_document, *input) : std::nullopt;

        shown.setEnabled(pin.enabled);

        if(!number)
        {
            shown.setValue(pin.value);
            return;
        }

        if(isJoined)
            number->prefix = "\xC3\x97 ";

        shown.setNumber(*number);
    }

    void MaterialNodes::showPicture(MaterialNode node)
    {
        const std::optional<engine::assets::AssetReference> texture = MaterialGraph::findTexture(m_document.getMaterial(), node);

        if(!texture)
            return;

        const TexturePictures::Picture* picture = m_pictures.find(*texture);
        m_boxes.at(node).box->setPicture(ui::NodePicture{picture ? picture->small : nullptr, m_pictures.describe(*texture) + "\nClick to use another texture"});
    }

    void MaterialNodes::showWires(const MaterialGraph& graph)
    {
        const auto findPin = [](const std::vector<ui::NodePin*>& pins, const std::string& name) -> const ui::NodePin&
        {
            return **std::ranges::find(pins, name, &ui::NodePin::getName);
        };

        m_view->clearWires();

        for(const MaterialGraph::Wire& wire : graph.wires)
            m_view->connect(findPin(m_boxes.at(wire.from).outputs, wire.output), findPin(m_boxes.at(wire.to).inputs, wire.input));
    }

    void MaterialNodes::arrange()
    {
        constexpr std::array k_column
        {
            MaterialNode::Color,
            MaterialNode::BaseColorTexture,
            MaterialNode::NormalTexture,
            MaterialNode::PackedTexture,
            MaterialNode::RoughnessTexture,
            MaterialNode::MetallicTexture,
            MaterialNode::OcclusionTexture,
            MaterialNode::GlowTexture
        };

        float height = 0.0f;

        for(const MaterialNode node : k_column)
        {
            const auto found = m_boxes.find(node);

            if(found == m_boxes.end())
                continue;

            const float left = node == MaterialNode::Color ? k_boxWidth - k_smallWidth : 0.0f;
            found->second.box->setPosition({left, height});
            height += m_view->getBoxSize(*found->second.box).y + k_rowGap;
        }

        ui::NodeBox& surface = *m_boxes.at(MaterialNode::Surface).box;
        const bool hasTexture = m_boxes.contains(MaterialNode::BaseColorTexture);
        const float left = k_boxWidth + k_columnGap + (hasTexture ? k_smallWidth + k_columnGap : 0.0f);
        const float free = height - k_rowGap - m_view->getBoxSize(surface).y;
        surface.setPosition(glm::round(math::Vec2(left, std::max(free * 0.5f, 0.0f))));

        placeMultiply();
    }

    void MaterialNodes::place(MaterialNode node)
    {
        if(node == MaterialNode::Surface)
            return;

        ui::NodeBox& box = *m_boxes.at(node).box;

        if(node == m_droppedNode)
        {
            placeAt(box, m_dropPlace);
            return;
        }

        if(const auto old = m_places.find(node); old != m_places.end())
        {
            box.setPosition(old->second);

            if(isFree(box))
                return;
        }

        if(node == MaterialNode::Multiply)
        {
            placeMultiply();
            return;
        }

        const auto texture = m_boxes.find(MaterialNode::BaseColorTexture);

        if(node == MaterialNode::Color && texture != m_boxes.end())
        {
            box.setPosition(texture->second.box->getPosition() + math::Vec2(k_boxWidth - k_smallWidth, -m_view->getBoxSize(box).y - k_rowGap));

            if(isFree(box))
                return;
        }

        placeInColumn(box);
    }

    void MaterialNodes::placeAt(ui::NodeBox& box, math::Vec2 place)
    {
        constexpr std::array k_corners{math::Vec2(0.0f, 0.0f), math::Vec2(1.0f, 0.0f), math::Vec2(0.0f, 1.0f), math::Vec2(1.0f, 1.0f)};
        const math::Vec2 size = m_view->getBoxSize(box);

        for(const math::Vec2 corner : k_corners)
        {
            box.setPosition(glm::round(place - corner * size));

            if(isFree(box))
                return;
        }

        box.setPosition(glm::round(place));
    }

    void MaterialNodes::placeMultiply()
    {
        const auto multiply = m_boxes.find(MaterialNode::Multiply);

        if(multiply == m_boxes.end())
            return;

        ui::NodeBox& box = *multiply->second.box;
        const math::Vec2 texture = m_boxes.at(MaterialNode::BaseColorTexture).box->getPosition();
        box.setPosition(glm::round(texture + math::Vec2(k_boxWidth + k_columnGap, -m_view->getBoxSize(box).y * 0.5f)));

        ui::NodeBox& surface = *m_boxes.at(MaterialNode::Surface).box;

        if(overlaps(box, surface))
            surface.setPosition({box.getPosition().x + k_smallWidth + k_columnGap, surface.getPosition().y});
    }

    void MaterialNodes::placeInColumn(ui::NodeBox& box)
    {
        const math::Vec2 size = m_view->getBoxSize(box);
        float top = 0.0f;

        for(const auto& [node, other] : m_boxes)
        {
            const math::Vec2 start = other.box->getPosition();
            const math::Vec2 end = start + m_view->getBoxSize(*other.box);

            if(other.box != &box && start.x < k_boxWidth && end.x > 0.0f)
                top = std::max(top, end.y + k_rowGap);
        }

        box.setPosition({k_boxWidth - size.x, top});
    }

    bool MaterialNodes::isFree(const ui::NodeBox& box) const
    {
        return std::ranges::none_of(m_boxes, [&](const auto& entry) { return entry.second.box != &box && overlaps(*entry.second.box, box); });
    }

    bool MaterialNodes::overlaps(const ui::NodeBox& a, const ui::NodeBox& b) const
    {
        const math::Vec2 startA = a.getPosition();
        const math::Vec2 startB = b.getPosition();
        const math::Vec2 endA = startA + m_view->getBoxSize(a);
        const math::Vec2 endB = startB + m_view->getBoxSize(b);

        return startA.x < endB.x && startB.x < endA.x && startA.y < endB.y && startB.y < endA.y;
    }

    std::string MaterialNodes::getTitle(MaterialNode node) const
    {
        switch(node)
        {
            case MaterialNode::Surface: return "Surface";
            case MaterialNode::Color: return "Color";
            case MaterialNode::Multiply: return "Multiply";
            default: break;
        }

        const std::optional<engine::assets::AssetReference> texture = MaterialGraph::findTexture(m_document.getMaterial(), node);

        if(!texture)
            return "Texture";

        const std::optional<std::filesystem::path> path = m_database.findPath(*texture);
        return path ? core::toUtf8(path->stem()) : core::toUtf8(core::fromUtf8(texture->lastPath).stem()) + " (missing)";
    }
} //namespace vlx::editor
