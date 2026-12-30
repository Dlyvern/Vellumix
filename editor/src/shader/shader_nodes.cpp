#include "shader/shader_nodes.hpp"

#include "asset_folders.hpp"
#include "linear_color.hpp"
#include "shader/make_shader.hpp"
#include "shader/texture_content.hpp"
#include "surface_numbers.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/platform/input.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <utility>

namespace vlx::editor
{
    using engine::assets::LineProblem;
    using engine::assets::MaterialFile;
    using engine::assets::NumberRange;
    using engine::assets::ShaderEnd;
    using engine::assets::ShaderGraph;
    using engine::assets::ShaderLine;
    using engine::assets::ShaderNode;
    using engine::assets::ShaderNodeKind;
    using engine::assets::ShaderNodeType;
    using engine::assets::ShaderPin;
    using engine::assets::ShaderValueType;
    using engine::assets::SurfaceInput;

    ShaderNodes::ShaderNodes(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures) : m_document(document), m_database(database), m_pictures(pictures)
    {
        setLayout({ui::Direction::Column});

        m_view = &add<ui::NodeView>();
        m_view->setStretch(1.0f);
        m_view->setWiresEditable(true);

        m_view->onSelected = [this](const ui::NodeBox* box)
        {
            m_selected = findNode(box).value_or(ShaderGraph::k_surface);
            reportSelection();
        };

        m_view->onPictureClicked = [this](const ui::NodeBox& box, math::Vec2 position) { pickTexture(findNode(&box), position); };
        m_view->findProblem = [this](const ui::NodePin& output, const ui::NodePin& input) { return findProblem(output, input); };
        m_view->onWireMoved = [this](const ui::WireMove& move) { moveLine(move); };

        m_view->onBoxMoved = [this](const ui::NodeBox& box)
        {
            ShaderGraph graph = *getGraph();
            graph.find(*findNode(&box))->place = box.getPosition();
            changeGraph("Move Box", std::move(graph));
        };

        m_view->onNumberChanged = [this](const ui::NodePin& pin, float number) { changeNumber(*findEnd(&pin), number); };
        m_view->onColorChanged = [this](const ui::NodeBox& box, ui::Color color)
        {
            ShaderGraph graph = *getGraph();
            graph.find(*findNode(&box))->color = toLinear(color);
            changeGraph("Change Color", std::move(graph));
        };

        m_view->canDrop = [this](const ui::DragData& data, const ui::NodeBox* box) { return canDrop(data, box); };
        m_view->onDropped = [this](const ui::DragData& data, const ui::NodeBox* box, math::Vec2 position) { drop(data.get<AssetFolders::Item>()->path, box, position); };

        m_picker = &m_view->add<TexturePicker>(m_database, assetPictures);
        m_picker->onClosed = [this] { focus(); };
        m_picker->onPicked = [this](const std::filesystem::path& file)
        {
            if(m_pickedNode)
            {
                setTexture(*m_pickedNode, file);
                return;
            }

            addTexture(file, m_pickedPlace);
            m_pickedNode = m_selected;
        };

        addMenu();
    }

    void ShaderNodes::addMenu()
    {
        struct Choice
        {
            ShaderNodeType type{ShaderNodeType::Surface};
            const char* tooltip{nullptr};
        };

        constexpr std::array k_choices
        {
            Choice{ShaderNodeType::Color, "One color that you choose"},
            Choice{ShaderNodeType::Number, "One number that you choose"},
            Choice{ShaderNodeType::Multiply, "A times B. Colors a texture or makes something weaker or stronger."},
            Choice{ShaderNodeType::Add, "A plus B. Puts one on top of the other, the result gets brighter."},
            Choice{ShaderNodeType::Mix, "Goes from A to B. Amount 0 shows only A, 1 shows only B, a texture shows both in different places."}
        };

        m_remove = &addAction("Remove", {platform::Key::Delete});
        m_remove->onTriggered = [this] { removeSelected(); };

        m_menu = &m_view->add<ui::Menu>();
        ui::Menu& boxes = m_menu->addMenu("Add a Box");

        ui::MenuItem& texture = boxes.addItem("Texture...");
        texture.setTooltip("A picture from the project");
        texture.onClicked = [this] { pickTexture(std::nullopt, m_menuPosition); };

        for(const Choice& choice : k_choices)
        {
            ui::MenuItem& item = boxes.addItem(std::string(ShaderNodeKind::get(choice.type).name));
            item.setTooltip(choice.tooltip);
            item.onClicked = [this, type = choice.type] { addNode({.type = type}, m_view->toPlace(m_menuPosition)); };
        }

        m_menu->addItem(*m_remove);
        m_menu->addSeparator();
        m_menu->addItem("Show All Nodes", "Home").onClicked = [this] { showAll(); };

        m_view->onMenuRequested = [this](const ui::NodeBox*, math::Vec2 position)
        {
            m_menuPosition = position;
            m_menu->openAt(position);
        };
    }

    void ShaderNodes::reset()
    {
        for(const auto& [node, box] : m_boxes)
            m_view->removeBox(*box.box);

        m_boxes.clear();
        m_selected = ShaderGraph::k_surface;
        m_failed.reset();
        m_pickedNode.reset();

        if(!getGraph())
            return;

        update();
        showAll();
        select(ShaderGraph::k_surface);
    }

    void ShaderNodes::update()
    {
        const ShaderGraph* graph = getGraph();

        if(!graph)
            return;

        const std::unordered_map<uint32_t, ShaderValueType> results = graph->findResults();
        removeMissing(*graph);

        for(const ShaderNode& node : graph->getNodes())
        {
            showNode(node);
            showPins(*graph, node, results.at(node.id));
        }

        showLines(*graph);
        m_view->setSelected(m_boxes.at(m_selected).box);
        m_remove->setEnabled(m_selected != ShaderGraph::k_surface);
    }

    void ShaderNodes::updatePicker()
    {
        m_picker->update();
    }

    void ShaderNodes::showAll()
    {
        m_view->showAll();
    }

    void ShaderNodes::focus()
    {
        m_view->requestFocus();
    }

    void ShaderNodes::setFailed(std::optional<uint32_t> node)
    {
        m_failed = node;

        for(const auto& [id, box] : m_boxes)
            box.box->setFailed(id == m_failed);
    }

    uint32_t ShaderNodes::getSelected() const
    {
        return m_selected;
    }

    void ShaderNodes::addNode(ShaderNode node, math::Vec2 place)
    {
        ShaderGraph graph = *getGraph();
        node.place = glm::round(place);

        const std::string name(ShaderNodeKind::get(node.type).name);
        const uint32_t id = graph.add(std::move(node));

        changeGraph("Add " + name, std::move(graph));
        update();
        select(id);
        m_view->scrollTo(*m_boxes.at(id).box);
    }

    void ShaderNodes::addTexture(const std::filesystem::path& file, math::Vec2 place)
    {
        addNode({.type = ShaderNodeType::Texture, .texture = m_database.makeTextureReference(file), .content = guessTextureContent(file)}, place);
    }

    void ShaderNodes::setTexture(uint32_t id, const std::filesystem::path& file)
    {
        ShaderGraph graph = *getGraph();
        ShaderNode* node = graph.find(id);

        if(!node || node->type != ShaderNodeType::Texture)
            return;

        node->texture = m_database.makeTextureReference(file);
        node->content = guessTextureContent(file);
        changeGraph("Change Texture", std::move(graph));
    }

    void ShaderNodes::pickTexture(std::optional<uint32_t> id, math::Vec2 position)
    {
        const ShaderNode* node = id ? getGraph()->find(*id) : nullptr;

        m_pickedNode = id;
        m_pickedPlace = m_view->toPlace(position);
        m_picker->setFile(node && node->texture ? m_database.findPath(*node->texture) : std::nullopt);
        m_picker->openAt(position);
    }

    void ShaderNodes::removeSelected()
    {
        ShaderGraph graph = *getGraph();
        graph.remove(m_selected);
        changeGraph("Remove Box", std::move(graph));
    }

    void ShaderNodes::moveLine(const ui::WireMove& move)
    {
        const std::optional<ShaderEnd> from = findEnd(move.output);
        const std::optional<ShaderEnd> oldInput = findEnd(move.oldInput);
        const std::optional<ShaderEnd> newInput = findEnd(move.newInput);
        ShaderGraph graph = *getGraph();

        if(oldInput)
            graph.cut(*oldInput);

        if(from && newInput)
            graph.join({*from, *newInput});

        changeGraph(newInput ? "Pull Line" : "Remove Line", std::move(graph));
    }

    void ShaderNodes::changeNumber(const ShaderEnd& pin, float number)
    {
        if(pin.node == ShaderGraph::k_surface)
        {
            changeSurfaceNumber(m_document, static_cast<SurfaceInput>(pin.pin), number);
            return;
        }

        ShaderGraph graph = *getGraph();
        graph.find(pin.node)->number = number;
        changeGraph("Change Number", std::move(graph));
    }

    void ShaderNodes::changeGraph(std::string_view label, ShaderGraph graph)
    {
        MaterialFile material = m_document.getMaterial();
        material.shader = std::move(graph);
        m_document.change(label, material);
    }

    bool ShaderNodes::canDrop(const ui::DragData& data, const ui::NodeBox* box) const
    {
        const AssetFolders::Item* item = data.get<AssetFolders::Item>();

        if(!item || item->type != AssetFolders::ItemType::Texture)
            return false;

        const std::optional<uint32_t> node = findNode(box);
        return !node || m_boxes.at(*node).type == ShaderNodeType::Texture;
    }

    void ShaderNodes::drop(const std::filesystem::path& file, const ui::NodeBox* box, math::Vec2 position)
    {
        const std::optional<uint32_t> node = findNode(box);

        if(!node)
        {
            addTexture(file, m_view->toPlace(position));
            return;
        }

        select(*node);
        setTexture(*node, file);
    }

    void ShaderNodes::select(uint32_t node)
    {
        m_selected = node;
        m_view->setSelected(m_boxes.at(node).box);
        reportSelection();
    }

    void ShaderNodes::reportSelection()
    {
        m_remove->setEnabled(m_selected != ShaderGraph::k_surface);

        if(onSelected)
            onSelected();
    }

    void ShaderNodes::removeMissing(const ShaderGraph& graph)
    {
        const size_t removed = std::erase_if(m_boxes, [&](const auto& entry)
        {
            const ShaderNode* node = graph.find(entry.first);

            if(node && node->type == entry.second.type)
                return false;

            m_view->removeBox(*entry.second.box);
            return true;
        });

        if(removed == 0 || m_boxes.contains(m_selected))
            return;

        m_selected = ShaderGraph::k_surface;
        reportSelection();
    }

    void ShaderNodes::showNode(const ShaderNode& node)
    {
        const auto [entry, isNew] = m_boxes.try_emplace(node.id);
        Box& box = entry->second;

        if(isNew)
        {
            const ShaderNodeKind& kind = ShaderNodeKind::get(node.type);

            box.type = node.type;
            box.box = &m_view->addBox("");
            box.box->setWidth(getBoxWidth(node.type));

            for(const ShaderPin& pin : kind.inputs)
                box.inputs.push_back(&box.box->addInput(std::string(pin.name)));

            for(const ShaderPin& pin : kind.outputs)
                box.outputs.push_back(&box.box->addOutput(std::string(pin.name)));
        }

        box.box->setTitle(getTitle(node));
        box.box->setFailed(node.id == m_failed);

        if(m_view->getDragged() != box.box)
            box.box->setPosition(node.place);

        if(node.type == ShaderNodeType::Color)
            box.box->setColor(toSrgb(node.color));

        if(!node.texture)
            return;

        const TexturePictures::Picture* picture = m_pictures.find(*node.texture);
        box.box->setPicture(ui::NodePicture{picture ? picture->small : nullptr, m_pictures.describe(*node.texture) + "\nClick to use another texture"});
    }

    void ShaderNodes::showPins(const ShaderGraph& graph, const ShaderNode& node, ShaderValueType result)
    {
        const ShaderNodeKind& kind = ShaderNodeKind::get(node.type);
        const Box& box = m_boxes.at(node.id);

        for(uint32_t index = 0; index < kind.inputs.size(); ++index)
        {
            const ShaderPin& pin = kind.inputs[index];
            ui::NodePin& shown = *box.inputs[index];
            const bool isJoined = graph.findSource({node.id, index}).has_value();
            const bool isSurface = node.type == ShaderNodeType::Surface;
            const bool isUsed = !isSurface || isSurfaceInputUsed(m_document.getMaterial(), static_cast<SurfaceInput>(index));
            const std::optional<ui::NodeNumber> number = isSurface && !isJoined ? findNumber(static_cast<SurfaceInput>(index)) : std::nullopt;

            if(number)
                shown.setNumber(*number);
            else
                shown.setValue(isSurface || isJoined ? std::string() : std::format("{:.2f}", pin.normalValue));

            shown.setEnabled(pin.ready && isUsed);
            shown.setColor(getColor(pin.type.value_or(result)));
        }

        for(size_t index = 0; index < kind.outputs.size(); ++index)
            box.outputs[index]->setColor(getColor(kind.outputs[index].type.value_or(result)));

        if(node.type != ShaderNodeType::Number)
            return;

        const NumberRange range = graph.findRange({node.id});
        box.outputs.front()->setNumber({.value = std::clamp(node.number, range.min, range.max), .min = range.min, .max = range.max});
    }

    void ShaderNodes::showLines(const ShaderGraph& graph)
    {
        m_view->clearWires();

        for(const ShaderLine& line : graph.getLines())
            m_view->connect(*m_boxes.at(line.from.node).outputs[line.from.pin], *m_boxes.at(line.to.node).inputs[line.to.pin]);
    }

    const ShaderGraph* ShaderNodes::getGraph() const
    {
        const std::optional<ShaderGraph>& shader = m_document.getMaterial().shader;
        return shader ? &*shader : nullptr;
    }

    std::optional<uint32_t> ShaderNodes::findNode(const ui::NodeBox* box) const
    {
        const auto found = std::ranges::find_if(m_boxes, [box](const auto& entry) { return entry.second.box == box; });
        return found == m_boxes.end() ? std::nullopt : std::optional(found->first);
    }

    std::optional<ShaderEnd> ShaderNodes::findEnd(const ui::NodePin* pin) const
    {
        for(const auto& [id, box] : m_boxes)
        {
            for(const auto* pins : {&box.inputs, &box.outputs})
            {
                const auto found = std::ranges::find(*pins, pin);

                if(found != pins->end())
                    return ShaderEnd{id, static_cast<uint32_t>(found - pins->begin())};
            }
        }

        return std::nullopt;
    }

    std::string ShaderNodes::findProblem(const ui::NodePin& output, const ui::NodePin& input) const
    {
        const std::optional<ShaderEnd> from = findEnd(&output);
        const std::optional<ShaderEnd> to = findEnd(&input);

        switch(from && to ? getGraph()->check({*from, *to}) : LineProblem::Unknown)
        {
            case LineProblem::None: return {};
            case LineProblem::Circle: return "That would go round in a circle";
            case LineProblem::ColorIntoNumber: return "A color does not fit into a number";
            case LineProblem::NotReady: return "Boxes can not fill this yet";
            case LineProblem::Unknown: break;
        }

        return "This does not fit";
    }

    std::string ShaderNodes::getTitle(const ShaderNode& node) const
    {
        if(node.type != ShaderNodeType::Texture || !node.texture)
            return std::string(ShaderNodeKind::get(node.type).name);

        const std::optional<std::filesystem::path> path = m_database.findPath(*node.texture);
        return path ? core::toUtf8(path->stem()) : core::toUtf8(core::fromUtf8(node.texture->lastPath).stem()) + " (missing)";
    }

    std::optional<ui::NodeNumber> ShaderNodes::findNumber(SurfaceInput input) const
    {
        const MaterialFile& material = m_document.getMaterial();
        const bool isOff = input == SurfaceInput::Occlusion || (input == SurfaceInput::Subsurface && material.subsurface <= 0.0f);
        return isOff || !isSurfaceInputUsed(material, input) ? std::nullopt : findSurfaceNumber(m_document, input);
    }

    ui::Color ShaderNodes::getColor(ShaderValueType type) const
    {
        return type == ShaderValueType::Color ? getTheme().accent : getTheme().textDim;
    }
} //namespace vlx::editor
